--TEST--
Pdo\Fourd
--EXTENSIONS--
pdo
pdo_4d
--SKIPIF--
<?php
if (PHP_VERSION_ID < 80400) die('skip needs PHP 8.4');
?>
--FILE--
<?php
require __DIR__ . '/helper.inc';
$db = test_connect('', [Pdo\Fourd::ATTR_PAGE_SIZE => 5], 'Pdo\Fourd');
var_dump($db->getAttribute(Pdo\Fourd::ATTR_PAGE_SIZE));
var_dump(get_class(PDO::connect(test_dsn(), test_user(), getenv('PDO_4D_TEST_PASSWORD') ?: '')));
foreach ((new ReflectionClass('Pdo\Fourd'))->getReflectionConstants() as $constant) {
	if ($constant->getDeclaringClass()->getName() === 'Pdo\Fourd') {
		echo $constant->getName(), ' ', var_export($constant->getValue() === constant('PDO::FOURD_' . $constant->getName()), true), "\n";
	}
}
?>
--EXPECT--
int(5)
string(9) "Pdo\Fourd"
ATTR_CHARSET true
ATTR_PREFERRED_IMAGE_TYPES true
ATTR_PAGE_SIZE true
ATTR_READ_TIMEOUT true
ATTR_TLS_ACTIVE true
ATTR_LEGACY_DATETIME true
