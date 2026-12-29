--TEST--
Large results are fetched in pages
--EXTENSIONS--
pdo
pdo_4d
--FILE--
<?php
require __DIR__ . '/helper.inc';
$db = test_connect(';page_size=3');
test_table($db, 'T_PAGE', 'id INT32, name VARCHAR(20)');
$insert = $db->prepare('INSERT INTO T_PAGE (id, name) VALUES (?, ?)');
for ($i = 1; $i <= 10; $i++) {
	$insert->execute([$i, "row $i"]);
}
$all = $db->query('SELECT id, name FROM T_PAGE ORDER BY id');
var_dump($all->rowCount());
echo json_encode($all->fetchAll(PDO::FETCH_KEY_PAIR)), "\n";

echo "-- two cursors at once\n";
$a = $db->query('SELECT id FROM T_PAGE ORDER BY id');
$b = $db->query('SELECT id FROM T_PAGE ORDER BY id DESC');
for ($i = 0; $i < 5; $i++) {
	echo $a->fetchColumn(), '/', $b->fetchColumn(), ' ';
}
$a->closeCursor();
echo $b->fetchColumn(), "\n";
var_dump($a->fetch());
$a->execute();
var_dump($a->fetchColumn());
unset($a, $b);

echo "-- no rows\n";
$none = $db->query('SELECT id FROM T_PAGE WHERE id > 100');
var_dump($none->rowCount(), $none->columnCount(), $none->fetch(), $none->fetchAll());
$db->exec('DROP TABLE T_PAGE');
?>
--EXPECT--
int(10)
{"1":"row 1","2":"row 2","3":"row 3","4":"row 4","5":"row 5","6":"row 6","7":"row 7","8":"row 8","9":"row 9","10":"row 10"}
-- two cursors at once
1/10 2/9 3/8 4/7 5/6 5
bool(false)
int(1)
-- no rows
int(0)
int(1)
bool(false)
array(0) {
}
