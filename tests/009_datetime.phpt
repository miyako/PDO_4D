--TEST--
Dates and times, and the format of PDO_4D 0.3
--EXTENSIONS--
pdo
pdo_4d
--FILE--
<?php
require __DIR__ . '/helper.inc';
$db = test_connect();
test_table($db, 'T_TIME', 'id INT32, moment TIMESTAMP, span INTERVAL');
$insert = $db->prepare('INSERT INTO T_TIME (id, moment, span) VALUES (?, ?, ?)');
$insert->execute([1, '2024-02-29', '00:00:00']);
$insert->execute([2, '1999-12-31', '23:59:59']);
$insert->execute([3, '2024/03/01', '08:30:15.250']);
$select = $db->prepare('SELECT moment, span FROM T_TIME ORDER BY id');
foreach ([false, true] as $legacy) {
	$db->setAttribute(PDO::FOURD_ATTR_LEGACY_DATETIME, $legacy);
	$select->execute();
	foreach ($select->fetchAll(PDO::FETCH_NUM) as $row) {
		echo implode(' | ', $row), "\n";
	}
}
$find = $db->prepare('SELECT id FROM T_TIME WHERE moment >= ? AND span > ? ORDER BY id');
$find->execute(['2024-01-01', '08:00:00']);
var_dump($find->fetchAll(PDO::FETCH_COLUMN));
$db->exec('DROP TABLE T_TIME');
?>
--EXPECT--
2024-02-29 | 00:00:00
1999-12-31 | 23:59:59
2024-03-01 | 08:30:15.250
2024/02/29 00:00:00.000 | 0
1999/12/31 00:00:00.000 | 86399000
2024/03/01 00:00:00.000 | 30615250
array(1) {
  [0]=>
  int(3)
}
