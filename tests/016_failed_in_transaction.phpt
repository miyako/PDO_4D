--TEST--
A statement that fails does not cost the transaction
--EXTENSIONS--
pdo
pdo_4d
--FILE--
<?php
require __DIR__ . '/helper.inc';
$db = test_connect(';page_size=2');
test_table($db, 'T_FAIL', 'id INT32 NOT NULL, n INT32, PRIMARY KEY (id)');
$db->exec('INSERT INTO T_FAIL (id, n) VALUES (1, 0)');
$insert = $db->prepare('INSERT INTO T_FAIL (id, n) VALUES (?, 1)');
$ids = fn () => implode(',', $db->query('SELECT id FROM T_FAIL ORDER BY id')->fetchAll(PDO::FETCH_COLUMN));
$code = function (callable $function): int {
	try {
		$function();
		return 0;
	} catch (PDOException $e) {
		return $e->errorInfo[1];
	}
};
/* 4D ends the transaction at some of these and not at others */
$bad = [
	'duplicate' => fn () => $insert->execute([1]),
	'no column' => fn () => $db->query('SELECT missing FROM T_FAIL'),
	'syntax' => fn () => $db->exec('SELEC'),
	'in a row' => fn () => $db->query('SELECT 1 / n FROM T_FAIL'),
	'in WHERE' => fn () => $db->query('SELECT id FROM T_FAIL WHERE 1 / n = 1'),
];
foreach (['rollBack', 'commit'] as $end) {
	echo "-- $end\n";
	foreach ($bad as $name => $fail) {
		$db->beginTransaction();
		$insert->execute([2]);
		$error = $code($fail);
		$insert->execute([3]);
		$again = $code($fail);
		$db->exec('INSERT INTO T_FAIL (id, n) VALUES (4, 1)');
		$inside = $ids();
		$db->$end();
		echo "$name: $error $again $inside => ", $ids(), "\n";
		$db->exec('DELETE FROM T_FAIL WHERE id > 1');
	}
	echo "all, before anything else: ";
	$db->beginTransaction();
	echo implode(' ', array_map($code, $bad));
	$insert->execute([2]);
	$insert->execute([3]);
	$db->$end();
	echo ' => ', $ids(), "\n";
	$db->exec('DELETE FROM T_FAIL WHERE id > 1');
}

echo "-- a value that 4D wants as another type is sent twice\n";
$typed = $db->prepare('INSERT INTO T_FAIL (id, n) VALUES (:id, :n)');
$db->beginTransaction();
$insert->execute([2]);
var_dump($typed->execute(['id' => '3', 'n' => '7']), $typed->rowCount(), $ids());
$db->rollBack();
var_dump($ids());

echo "-- without exceptions\n";
$db->setAttribute(PDO::ATTR_ERRMODE, PDO::ERRMODE_SILENT);
$db->beginTransaction();
$db->exec('INSERT INTO T_FAIL (id) VALUES (2)');
var_dump($db->exec('INSERT INTO T_FAIL (id) VALUES (1)'), $db->errorInfo()[1]);
$db->exec('INSERT INTO T_FAIL (id) VALUES (3)');
var_dump($db->inTransaction(), $db->rollBack(), $ids());
$db->setAttribute(PDO::ATTR_ERRMODE, PDO::ERRMODE_EXCEPTION);

echo "-- a result is still read page by page\n";
$db->beginTransaction();
foreach ([2, 3, 4, 5] as $id) {
	$insert->execute([$id]);
}
$rows = $db->query('SELECT id FROM T_FAIL ORDER BY id');
echo $rows->fetchColumn();
$code($bad['duplicate']);
$insert->execute([6]);
var_dump($db->exec('UPDATE T_FAIL SET n = 2 WHERE id > 3'));
echo implode(',', $rows->fetchAll(PDO::FETCH_COLUMN)), "\n";
$db->commit();
var_dump($ids());

echo "-- leaving without commit\n";
$other = test_connect();
$other->beginTransaction();
$other->exec('INSERT INTO T_FAIL (id) VALUES (7)');
test_attempt(fn () => $other->exec('INSERT INTO T_FAIL (id) VALUES (1)'));
$other->exec('INSERT INTO T_FAIL (id) VALUES (8)');
unset($other);
var_dump($ids());

echo "-- SQL that controls the transaction is left alone\n";
$db->beginTransaction();
$insert->execute([7]);
$db->exec("/* by hand */ -- really\n rollback transaction");
$db->rollBack();
var_dump($ids());
unset($rows);
$db->exec('DROP TABLE T_FAIL');
?>
--EXPECT--
-- rollBack
duplicate: 1248 1248 1,2,3,4 => 1
no column: 1102 1102 1,2,3,4 => 1
syntax: 1301 1301 1,2,3,4 => 1
in a row: 1113 1113 1,2,3,4 => 1
in WHERE: 1113 1113 1,2,3,4 => 1
all, before anything else: 1248 1102 1301 1113 1113 => 1
-- commit
duplicate: 1248 1248 1,2,3,4 => 1,2,3,4
no column: 1102 1102 1,2,3,4 => 1,2,3,4
syntax: 1301 1301 1,2,3,4 => 1,2,3,4
in a row: 1113 1113 1,2,3,4 => 1,2,3,4
in WHERE: 1113 1113 1,2,3,4 => 1,2,3,4
all, before anything else: 1248 1102 1301 1113 1113 => 1,2,3
-- a value that 4D wants as another type is sent twice
bool(true)
int(1)
string(5) "1,2,3"
string(1) "1"
-- without exceptions
bool(false)
int(1248)
bool(true)
bool(true)
string(1) "1"
-- a result is still read page by page
1int(3)
2,3,4,5
string(11) "1,2,3,4,5,6"
-- leaving without commit
23000 1248 Failed to execute statement. (duplicate value in a unique column)
string(11) "1,2,3,4,5,6"
-- SQL that controls the transaction is left alone
string(11) "1,2,3,4,5,6"
