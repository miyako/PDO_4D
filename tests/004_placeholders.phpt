--TEST--
Placeholders are found where SQL allows them
--EXTENSIONS--
pdo
pdo_4d
--FILE--
<?php
require __DIR__ . '/helper.inc';
$db = test_connect();
$sql = "SELECT ID, ':no', '?', 'it''s :no' /* ? :no */ FROM Types -- ? :no\n WHERE [ID] = :id AND ID <> :other AND ID = :id";
$statement = $db->prepare($sql);
$statement->execute(['id' => 1, 'other' => 2]);
var_dump($statement->fetch(PDO::FETCH_NUM));

test_attempt(fn () => $statement->execute(['id' => 1]));
test_attempt(fn () => $statement->execute(['id' => 1, 'other' => 2, 'more' => 3]));
test_attempt(fn () => $db->prepare('SELECT ID FROM Types WHERE ID = ? AND ID = :id'));
test_attempt(fn () => $db->prepare('SELECT ID FROM Types WHERE ID = ?')->execute());
test_attempt(fn () => $db->prepare('SELECT ID FROM Types; DELETE FROM Types'));
test_attempt(fn () => $db->exec('DELETE FROM Types WHERE ID = 999; DELETE FROM Types WHERE ID = 998'));
test_attempt(fn () => $db->prepare("SELECT ID FROM Types WHERE label = '\0'"));
var_dump($db->query('SELECT ID FROM Types WHERE ID = 1;')->fetchColumn());
?>
--EXPECT--
array(4) {
  [0]=>
  int(1)
  [1]=>
  string(3) ":no"
  [2]=>
  string(1) "?"
  [3]=>
  string(8) "it's :no"
}
HY093 0 Not all parameters of the statement were bound
HY093 0 The statement has no such parameter
HY093 0 Named and positional parameters cannot be mixed
HY093 0 Not all parameters of the statement were bound
HYC00 0 4D SQL statements must be executed one at a time
HYC00 0 4D SQL statements must be executed one at a time
42000 0 SQL statement contains a NUL byte
int(1)
