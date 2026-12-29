--TEST--
Module, constants and INI
--EXTENSIONS--
pdo
pdo_4d
--FILE--
<?php
var_dump(in_array('4D', PDO::getAvailableDrivers(), true));
var_dump(ini_get('pdo_4d.timeout'));
foreach ((new ReflectionClass('PDO'))->getConstants() as $name => $value) {
	if (str_starts_with($name, 'FOURD_')) {
		echo "PDO::$name = $value\n";
	}
}
?>
--EXPECT--
bool(true)
string(2) "30"
PDO::FOURD_ATTR_CHARSET = 1000
PDO::FOURD_ATTR_PREFERRED_IMAGE_TYPES = 1001
PDO::FOURD_ATTR_PAGE_SIZE = 1002
PDO::FOURD_ATTR_READ_TIMEOUT = 1003
PDO::FOURD_ATTR_TLS_ACTIVE = 1004
PDO::FOURD_ATTR_LEGACY_DATETIME = 1005
