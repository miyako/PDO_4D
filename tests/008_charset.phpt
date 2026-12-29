--TEST--
Other character sets, through mbstring
--EXTENSIONS--
pdo
pdo_4d
--SKIPIF--
<?php
if (!extension_loaded('mbstring')) die('skip needs mbstring');
?>
--FILE--
<?php
require __DIR__ . '/helper.inc';
$db = test_connect(';charset=ISO-8859-1');
var_dump($db->getAttribute(PDO::FOURD_ATTR_CHARSET));
test_table($db, 'T_CHARSET', 'name VARCHAR(20)');
$db->prepare('INSERT INTO T_CHARSET (name) VALUES (?)')->execute(["caf\xe9"]);
$db->exec("INSERT INTO T_CHARSET (name) VALUES ('\xe9t\xe9')");
$statement = $db->query('SELECT name FROM T_CHARSET ORDER BY name');
echo implode(' ', array_map('bin2hex', $statement->fetchAll(PDO::FETCH_COLUMN))), "\n";

$statement = $db->prepare('SELECT name FROM T_CHARSET ORDER BY name');
var_dump($statement->setAttribute(PDO::FOURD_ATTR_CHARSET, 'UTF-8'), $statement->getAttribute(PDO::FOURD_ATTR_CHARSET));
$statement->execute();
echo implode(' ', $statement->fetchAll(PDO::FETCH_COLUMN)), "\n";

$db->setAttribute(PDO::FOURD_ATTR_CHARSET, 'SJIS');
$db->prepare('INSERT INTO T_CHARSET (name) VALUES (?)')->execute(["\x93\xfa\x96\x7b"]);
$db->setAttribute(PDO::FOURD_ATTR_CHARSET, 'utf8');
echo $db->query("SELECT name FROM T_CHARSET WHERE name = '日本'")->fetchColumn(), "\n";
test_attempt(fn () => $db->setAttribute(PDO::FOURD_ATTR_CHARSET, 'no-such-charset'));
$db->exec('DROP TABLE T_CHARSET');
?>
--EXPECT--
string(10) "ISO-8859-1"
636166e9 e974e9
bool(true)
string(5) "UTF-8"
café été
日本
ValueError: mb_convert_encoding(): Argument #3 ($from_encoding) contains invalid encoding "no-such-charset"
