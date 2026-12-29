--TEST--
Errors have an SQLSTATE and 4D's number
--EXTENSIONS--
pdo
pdo_4d
--FILE--
<?php
require __DIR__ . '/helper.inc';
$db = test_connect();
test_table($db, 'T_ERR', 'id INT32 NOT NULL, name VARCHAR(10), PRIMARY KEY (id)');
$db->exec("INSERT INTO T_ERR (id) VALUES (1)");
foreach ([
	'SELEC',
	'SELECT * FROM missing',
	'SELECT missing FROM T_ERR',
	'INSERT INTO T_ERR (id) VALUES (1)',
	"SELECT id FROM T_ERR WHERE id = 'x'",
	'CREATE TABLE T_ERR (id INT32)',
] as $sql) {
	test_attempt(fn () => $db->query($sql));
}
$statement = $db->prepare('SELECT id FROM T_ERR WHERE id = ?');
test_attempt(fn () => $statement->execute(['not a number']));
echo "-- the connection and the statement are still usable\n";
$statement->execute([1]);
var_dump($statement->fetchColumn(), $statement->errorInfo());

echo "-- silent mode\n";
$db->setAttribute(PDO::ATTR_ERRMODE, PDO::ERRMODE_SILENT);
var_dump($db->exec('SELEC'), $db->errorCode(), $db->errorInfo()[1]);
var_dump($db->query('SELECT missing FROM T_ERR'));
$db->setAttribute(PDO::ATTR_ERRMODE, PDO::ERRMODE_EXCEPTION);

test_attempt(fn () => $db->lastInsertId());
test_attempt(fn () => $db->prepare('SELECT id FROM T_ERR', [PDO::ATTR_CURSOR => PDO::CURSOR_SCROLL]));
$db->exec('DROP TABLE T_ERR');
?>
--EXPECT--
42601 1301 Failed to parse statement. (syntax error or reserved word)
42S02 1101 Failed to execute statement. (table does not exist)
42S22 1102 Failed to execute statement. (column does not exist)
23000 1248 Failed to execute statement. (duplicate value in a unique column)
HY004 1108 Failed to execute statement. (incompatible types)
42S01 1136 Failed to execute statement. (table already exists)
HY004 1108 Failed to execute statement. (incompatible types)
-- the connection and the statement are still usable
int(1)
array(3) {
  [0]=>
  string(5) "00000"
  [1]=>
  NULL
  [2]=>
  NULL
}
-- silent mode
bool(false)
string(5) "42601"
int(1301)
bool(false)
IM001 0 SQLSTATE[IM001]: Driver does not support this function: driver does not support lastInsertId()
HYC00 0 Only forward-only cursors are supported
