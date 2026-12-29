--TEST--
A connection that breaks is reported, not waited for
--EXTENSIONS--
pdo
pdo_4d
--SKIPIF--
<?php
if (getenv('PDO_4D_TEST_DSN')) die('skip has a recording of its own');
?>
--FILE--
<?php
require __DIR__ . '/helper.inc';
$db = test_connect();
$statement = $db->prepare('SELECT ID FROM Types');
test_attempt(fn () => $statement->execute());
var_dump($db->getAttribute(PDO::ATTR_CONNECTION_STATUS));
test_attempt(fn () => $statement->execute());
test_attempt(fn () => $db->exec('DELETE FROM Types'));
unset($statement, $db);

echo "-- a server that stops answering\n";
$db = test_connect(';read_timeout=1');
$start = microtime(true);
try {
	$db->query('SELECT ID FROM Types');
} catch (PDOException $e) {
	echo $e->errorInfo[0], "\n";
}
var_dump(microtime(true) - $start < 5);
?>
--EXPECT--
08S01 -1 server closed the connection
string(12) "Disconnected"
08S01 -1 The connection to the 4D SQL server was lost
08S01 -1 The connection to the 4D SQL server was lost
-- a server that stops answering
08S01
bool(true)
