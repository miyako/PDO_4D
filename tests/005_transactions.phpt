--TEST--
Transactions
--EXTENSIONS--
pdo
pdo_4d
--FILE--
<?php
require __DIR__ . '/helper.inc';
$db = test_connect();
test_table($db, 'T_TXN', 'id INT32');
/* 4D cannot read a table whose first record ever was read and then rolled back */
$db->exec('INSERT INTO T_TXN (id) VALUES (0)');
$ids = fn () => implode(',', $db->query('SELECT id FROM T_TXN ORDER BY id')->fetchAll(PDO::FETCH_COLUMN));
var_dump($db->beginTransaction(), $db->inTransaction());
var_dump($db->exec('INSERT INTO T_TXN (id) VALUES (1)'), $ids());
var_dump($db->rollBack(), $db->inTransaction(), $ids());
$db->beginTransaction();
$db->exec('INSERT INTO T_TXN (id) VALUES (2)');
var_dump($db->commit(), $ids());
test_attempt(fn () => $db->commit());

echo "-- leaving without commit\n";
$other = test_connect();
$other->beginTransaction();
$other->exec('INSERT INTO T_TXN (id) VALUES (3)');
unset($other);
var_dump($ids());
$db->exec('DROP TABLE T_TXN');
?>
--EXPECT--
bool(true)
bool(true)
int(1)
string(3) "0,1"
bool(true)
bool(false)
string(1) "0"
bool(true)
string(3) "0,2"
- - There is no active transaction
-- leaving without commit
string(3) "0,2"
