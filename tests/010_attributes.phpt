--TEST--
Connection attributes
--EXTENSIONS--
pdo
pdo_4d
--FILE--
<?php
require __DIR__ . '/helper.inc';
$db = test_connect('', [PDO::FOURD_ATTR_PAGE_SIZE => 7, PDO::FOURD_ATTR_READ_TIMEOUT => 4, PDO::ATTR_TIMEOUT => 5, PDO::ATTR_DEFAULT_FETCH_MODE => PDO::FETCH_NUM]);
foreach (['ATTR_DRIVER_NAME', 'ATTR_CLIENT_VERSION', 'ATTR_CONNECTION_STATUS', 'ATTR_EMULATE_PREPARES', 'ATTR_AUTOCOMMIT', 'FOURD_ATTR_CHARSET', 'FOURD_ATTR_PREFERRED_IMAGE_TYPES', 'FOURD_ATTR_PAGE_SIZE', 'FOURD_ATTR_READ_TIMEOUT', 'FOURD_ATTR_TLS_ACTIVE', 'FOURD_ATTR_LEGACY_DATETIME'] as $name) {
	echo $name, ' ', json_encode($db->getAttribute(constant("PDO::$name"))), "\n";
}
var_dump($db->setAttribute(PDO::ATTR_EMULATE_PREPARES, false), $db->setAttribute(PDO::FOURD_ATTR_READ_TIMEOUT, 3), $db->getAttribute(PDO::FOURD_ATTR_READ_TIMEOUT));
test_attempt(fn () => $db->setAttribute(PDO::FOURD_ATTR_PAGE_SIZE, 0));
test_attempt(fn () => $db->setAttribute(PDO::FOURD_ATTR_READ_TIMEOUT, -1));
test_attempt(fn () => $db->setAttribute(PDO::FOURD_ATTR_PREFERRED_IMAGE_TYPES, 'png'));
test_attempt(fn () => $db->getAttribute(PDO::ATTR_SERVER_VERSION));

echo "-- quoting\n";
echo $db->quote("it's"), ' ', $db->quote("\0\xab", PDO::PARAM_LOB), "\n";
var_dump($db->quote("nul\0"));
var_dump($db->query('SELECT ID, ' . $db->quote("back\\slash 'quoted'") . ' FROM Types WHERE ID = 1')->fetch());

echo "-- letter case and NULL handling are PDO's\n";
$db->setAttribute(PDO::ATTR_CASE, PDO::CASE_LOWER);
echo json_encode($db->query('SELECT ID, label FROM Types WHERE ID = 1')->fetch(PDO::FETCH_ASSOC)), "\n";
$db->setAttribute(PDO::ATTR_STRINGIFY_FETCHES, true);
var_dump($db->query('SELECT ID FROM Types WHERE ID = 1')->fetchColumn());
?>
--EXPECT--
ATTR_DRIVER_NAME "4D"
ATTR_CLIENT_VERSION "lib4d_sql 2.0.1"
ATTR_CONNECTION_STATUS "Connected"
ATTR_EMULATE_PREPARES false
ATTR_AUTOCOMMIT true
FOURD_ATTR_CHARSET "UTF-8"
FOURD_ATTR_PREFERRED_IMAGE_TYPES ""
FOURD_ATTR_PAGE_SIZE 7
FOURD_ATTR_READ_TIMEOUT 4
FOURD_ATTR_TLS_ACTIVE false
FOURD_ATTR_LEGACY_DATETIME false
bool(true)
bool(true)
int(3)
ValueError: The page size must be between 1 and 2147483647 rows
ValueError: The read timeout must be between 0 and 2147483 seconds
HYC00 0 The preferred image types are part of the login; pass them to the constructor
IM001 0 SQLSTATE[IM001]: Driver does not support this function: driver does not support that attribute
-- quoting
'it''s' X'00AB'
bool(false)
array(2) {
  [0]=>
  int(1)
  [1]=>
  string(19) "back\slash 'quoted'"
}
-- letter case and NULL handling are PDO's
{"id":1,"label":"seed"}
string(1) "1"
