--TEST--
Transactions started in SQL, and statements outside of any
--EXTENSIONS--
pdo
pdo_4d
--FILE--
<?php
require __DIR__ . '/helper.inc';
$db = test_connect();
test_table($db, 'T_SQL', 'id INT32 NOT NULL, n INT32, v INT32, PRIMARY KEY (id)');
foreach ([[1, 1], [2, 2], [3, 0], [4, 5]] as [$id, $n]) {
	$db->exec("INSERT INTO T_SQL (id, n, v) VALUES ($id, $n, 7)");
}
$column = fn (string $sql) => implode(',', $db->query($sql)->fetchAll(PDO::FETCH_COLUMN));
$ids = fn () => $column('SELECT id FROM T_SQL ORDER BY id');
$add = fn (int $id) => $db->exec("INSERT INTO T_SQL (id) VALUES ($id)");
$clean = fn () => $db->exec('DELETE FROM T_SQL WHERE id > 4');
$bad = ['duplicate' => fn () => $add(1), 'syntax' => fn () => $db->exec('SELEC')];

foreach ($bad as $name => $fail) {
	foreach (['ROLLBACK', 'COMMIT'] as $end) {
		echo "-- START, $name, $end\n";
		$db->exec("/* by hand */ start transaction");
		$add(5);
		test_attempt($fail);
		$add(6);
		var_dump($db->inTransaction(), $db->getAttribute(PDO::ATTR_AUTOCOMMIT));
		$db->prepare("$end TRANSACTION")->execute();
		var_dump($db->inTransaction(), $ids());
		$clean();
	}
}

echo "-- started in SQL, ended by PDO\n";
$db->query('START TRANSACTION');
test_attempt(fn () => $db->beginTransaction());
$add(5);
test_attempt($bad['syntax']);
$db->commit();
var_dump($db->inTransaction(), $ids());
$clean();

echo "-- one within the other\n";
$db->beginTransaction();
$add(5);
test_attempt($bad['syntax']);
$db->exec('START TRANSACTION');
$add(6);
$db->exec('ROLLBACK TRANSACTION');
$db->exec('START TRANSACTION');
$add(7);
$db->exec('COMMIT TRANSACTION');
$add(8);
$db->commit();
var_dump($ids());
$clean();

foreach ($bad as $name => $fail) {
	echo "-- $name in the inner one\n";
	$db->beginTransaction();
	$add(5);
	$db->exec('START TRANSACTION');
	$add(6);
	test_attempt($fail);
	test_attempt(fn () => $add(7));
	test_attempt(fn () => $db->exec('COMMIT TRANSACTION'));
	$db->exec('ROLLBACK TRANSACTION');
	test_attempt(fn () => $add(8));
	test_attempt(fn () => $db->commit());
	var_dump($db->inTransaction(), $db->rollBack(), $db->inTransaction(), $ids());
	$add(9);
	var_dump($ids());
	$clean();
}

echo "-- the only work so far was done in the inner one\n";
$db->beginTransaction();
$db->exec('START TRANSACTION');
$add(5);
$db->exec('COMMIT TRANSACTION');
test_attempt($bad['duplicate']);
$add(6);
$db->commit();
var_dump($ids());
$clean();

echo "-- both are ended by commit()\n";
$db->beginTransaction();
$add(5);
$db->exec('START TRANSACTION');
$add(6);
$db->commit();
$add(7);
var_dump($ids());
$clean();

echo "-- outside of a transaction: all or nothing\n";
$values = fn () => $column('SELECT v FROM T_SQL ORDER BY id');
test_attempt(fn () => $db->exec('UPDATE T_SQL SET v = 100 / n'));
var_dump($values());
$update = $db->prepare('UPDATE T_SQL SET v = :v / n');
test_attempt(fn () => $update->execute(['v' => 100]));
var_dump($values(), $db->exec('UPDATE T_SQL SET v = 8 WHERE id < 3'), $values());
$update = $db->prepare('UPDATE T_SQL SET v = ? WHERE id > ?');
$update->execute(['9', '1']);
var_dump($update->rowCount(), $values());
test_table($db, 'T_COPY', 'id INT32 NOT NULL, PRIMARY KEY (id)');
test_attempt(fn () => $db->exec('INSERT INTO T_COPY (id) SELECT v FROM T_SQL'));
var_dump($column('SELECT id FROM T_COPY'), $db->exec('INSERT INTO T_COPY (id) SELECT id FROM T_SQL'));
var_dump($column('SELECT id FROM T_COPY ORDER BY id'));
var_dump($db->exec('DELETE FROM T_COPY WHERE id > 1'), $db->inTransaction());

echo "-- and inside\n";
$db->beginTransaction();
$add(5);
test_attempt(fn () => $db->exec('UPDATE T_SQL SET v = 100 / n'));
$db->commit();
var_dump($values(), $ids());

echo "-- INSERT with several rows\n";
$db->exec('DELETE FROM T_COPY');
$db->exec('INSERT INTO T_COPY (id) VALUES (20)');
$copied = fn () => $column('SELECT id FROM T_COPY ORDER BY id');
test_attempt(fn () => $db->exec('INSERT INTO T_COPY (id) VALUES (21), (20)'));
var_dump($copied());
$insert = $db->prepare('INSERT INTO T_COPY (id) VALUES (?), (?), (?)');
test_attempt(fn () => $insert->execute([22, 23, 20]));
var_dump($copied(), $insert->execute([24, 25, 26]), $insert->rowCount(), $copied());
$db->exec('DROP TABLE T_COPY');
$db->exec('DROP TABLE T_SQL');
?>
--EXPECT--
-- START, duplicate, ROLLBACK
23000 1248 Failed to execute statement. (duplicate value in a unique column)
bool(true)
bool(false)
bool(false)
string(7) "1,2,3,4"
-- START, duplicate, COMMIT
23000 1248 Failed to execute statement. (duplicate value in a unique column)
bool(true)
bool(false)
bool(false)
string(11) "1,2,3,4,5,6"
-- START, syntax, ROLLBACK
42601 1301 Failed to parse statement. (syntax error or reserved word)
bool(true)
bool(false)
bool(false)
string(7) "1,2,3,4"
-- START, syntax, COMMIT
42601 1301 Failed to parse statement. (syntax error or reserved word)
bool(true)
bool(false)
bool(false)
string(11) "1,2,3,4,5,6"
-- started in SQL, ended by PDO
- - There is already an active transaction
42601 1301 Failed to parse statement. (syntax error or reserved word)
bool(false)
string(9) "1,2,3,4,5"
-- one within the other
42601 1301 Failed to parse statement. (syntax error or reserved word)
string(13) "1,2,3,4,5,7,8"
-- duplicate in the inner one
23000 1248 Failed to execute statement. (duplicate value in a unique column)
25P02 0 An error has undone the nested transactions; roll back each of them first
25P02 0 An error has undone the nested transactions; roll back each of them first
25P02 0 An error has undone the nested transactions; roll back each of them first
25P02 0 An error has undone the nested transactions; roll back each of them first
bool(true)
bool(true)
bool(false)
string(7) "1,2,3,4"
string(9) "1,2,3,4,9"
-- syntax in the inner one
42601 1301 Failed to parse statement. (syntax error or reserved word)
25P02 0 An error has undone the nested transactions; roll back each of them first
25P02 0 An error has undone the nested transactions; roll back each of them first
25P02 0 An error has undone the nested transactions; roll back each of them first
25P02 0 An error has undone the nested transactions; roll back each of them first
bool(true)
bool(true)
bool(false)
string(7) "1,2,3,4"
string(9) "1,2,3,4,9"
-- the only work so far was done in the inner one
23000 1248 Failed to execute statement. (duplicate value in a unique column)
string(11) "1,2,3,4,5,6"
-- both are ended by commit()
string(13) "1,2,3,4,5,6,7"
-- outside of a transaction: all or nothing
22012 1113 Failed to execute statement. (division by zero)
string(7) "7,7,7,7"
22012 1113 Failed to execute statement. (division by zero)
string(7) "7,7,7,7"
int(2)
string(7) "8,8,7,7"
int(3)
string(7) "8,9,9,9"
HY000 1204 Failed to execute statement.
string(0) ""
int(4)
string(7) "1,2,3,4"
int(3)
bool(false)
-- and inside
22012 1113 Failed to execute statement. (division by zero)
string(8) "8,9,9,9,"
string(9) "1,2,3,4,5"
-- INSERT with several rows
HY000 1193 Failed to execute statement.
string(2) "20"
HY000 1193 Failed to execute statement.
string(2) "20"
bool(true)
int(3)
string(11) "20,24,25,26"
