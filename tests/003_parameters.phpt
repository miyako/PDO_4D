--TEST--
Parameters keep or find the type 4D needs
--EXTENSIONS--
pdo
pdo_4d
--FILE--
<?php
require __DIR__ . '/helper.inc';
$db = test_connect();
test_table($db, 'T_PARAMS', 'id INT32, flag BOOLEAN, huge INT64, amount REAL, code VARCHAR(20), born TIMESTAMP, raw BLOB');
$insert = $db->prepare('INSERT INTO T_PARAMS (id, flag, huge, amount, code, born, raw) VALUES (?, ?, ?, ?, ?, ?, ?)');

echo "-- PHP types given to execute()\n";
$insert->execute([1, true, PHP_INT_MAX, 1.5, 'one', '2024-02-29', null]);
echo "-- numbers as text, text as numbers\n";
$insert->execute(['2', false, '3000000000', '2.25', 77, null, null]);
var_dump($insert->rowCount());
echo "-- explicit types\n";
$stream = fopen('php://memory', 'w+b');
fwrite($stream, "\0\1\2\xff");
rewind($stream);
foreach ([[3, PDO::PARAM_INT], ['1', PDO::PARAM_BOOL], ['5', PDO::PARAM_INT], ['0.5', PDO::PARAM_STR], ["it's ünï 𝄞", PDO::PARAM_STR], [null, PDO::PARAM_NULL], [$stream, PDO::PARAM_LOB]] as $i => [$value, $type]) {
	$insert->bindValue($i + 1, $value, $type);
}
$insert->execute();

foreach ($db->query('SELECT * FROM T_PARAMS ORDER BY id', PDO::FETCH_NUM) as $row) {
	$row[6] = $row[6] === null ? null : bin2hex($row[6]);
	echo json_encode($row, JSON_UNESCAPED_UNICODE | JSON_PRESERVE_ZERO_FRACTION), "\n";
}

echo "-- lookups\n";
$select = $db->prepare('SELECT id FROM T_PARAMS WHERE code = :code');
foreach (['one', 'it\'s ünï 𝄞', '77', 77, 'none'] as $code) {
	$select->execute(['code' => $code]);
	var_dump($select->fetchColumn());
}
$select = $db->prepare('SELECT code FROM T_PARAMS WHERE id = ?');
foreach ([1, '1', '2'] as $id) {
	$select->execute([$id]);
	var_dump($select->fetchColumn());
}
echo "-- by reference\n";
$select->bindParam(1, $id);
foreach ([3, 2] as $id) {
	$select->execute();
	var_dump($select->fetchColumn());
}
echo "-- NULL\n";
$update = $db->prepare('UPDATE T_PARAMS SET code = :code WHERE id = :id');
var_dump($update->execute([':code' => null, ':id' => 1]), $update->rowCount());
var_dump($db->query('SELECT COUNT(*) FROM T_PARAMS WHERE code IS NULL')->fetchColumn());

echo "-- text that is not UTF-8\n";
test_attempt(fn () => $update->execute(['code' => "\xff\xfe", 'id' => 1]));
$db->exec('DROP TABLE T_PARAMS');
?>
--EXPECT--
-- PHP types given to execute()
-- numbers as text, text as numbers
int(1)
-- explicit types
[1,true,9223372036854775807,1.5,"one","2024-02-29",null]
[2,false,3000000000,2.25,"77",null,null]
[3,true,5,0.5,"it's ünï 𝄞",null,"000102ff"]
-- lookups
int(1)
int(3)
int(2)
int(2)
bool(false)
string(3) "one"
string(3) "one"
string(2) "77"
-- by reference
string(15) "it's ünï 𝄞"
string(2) "77"
-- NULL
bool(true)
int(1)
int(1)
-- text that is not UTF-8
22021 0 A text parameter is not valid UTF-8; bind binary data as PDO::PARAM_LOB
