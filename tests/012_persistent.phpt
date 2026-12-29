--TEST--
Persistent connections
--EXTENSIONS--
pdo
pdo_4d
--FILE--
<?php
require __DIR__ . '/helper.inc';
$options = [PDO::ATTR_PERSISTENT => true];
$db = test_connect('', $options);
$db->setAttribute(PDO::FOURD_ATTR_PAGE_SIZE, 11);
var_dump($db->query('SELECT label FROM Types WHERE ID = 1')->fetchColumn());
test_attempt(fn () => $db->exec('SELEC'));
unset($db);
$db = test_connect('', $options);
var_dump($db->getAttribute(PDO::FOURD_ATTR_PAGE_SIZE)); /* the same connection */
var_dump($db->query('SELECT label FROM Types WHERE ID = 1')->fetchColumn());
?>
--EXPECT--
string(4) "seed"
42601 1301 Failed to parse statement. (syntax error or reserved word)
int(11)
string(4) "seed"
