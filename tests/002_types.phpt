--TEST--
Every column type arrives as the matching PHP type
--EXTENSIONS--
pdo
pdo_4d
--FILE--
<?php
require __DIR__ . '/helper.inc';
$db = test_connect();
test_table($db, 'T_TYPES', 'id INT32, flag BOOLEAN, tiny INT16, huge INT64, amount REAL, exact NUMERIC, big_day TIMESTAMP, span INTERVAL, code VARCHAR(20), body CLOB, raw BLOB, uid UUID');
$db->exec("INSERT INTO T_TYPES (id, flag, tiny, huge, amount, exact, big_day, span, code, body, raw)
	VALUES (-5, TRUE, 32000, 9007199254740993, 0.1, 42, '2024-02-29', '08:30:15.250', 'abc', 'long text', X'00FF10')");
$db->exec('INSERT INTO T_TYPES (id) VALUES (NULL)');
$statement = $db->query('SELECT id AS id, flag AS flag, tiny AS tiny, huge AS huge, amount AS amount, exact AS exact, big_day AS big_day, span AS span, code AS code, body AS body, raw AS raw FROM T_TYPES ORDER BY code DESC');
$row = $statement->fetch(PDO::FETCH_ASSOC);
$row['raw'] = bin2hex($row['raw']);
var_dump($row);
var_dump(array_unique($statement->fetch(PDO::FETCH_NUM)) === [null]);
var_dump($statement->fetch());
for ($i = 0; $i < $statement->columnCount(); $i++) {
	$meta = $statement->getColumnMeta($i);
	echo $meta['name'], ' ', $meta['native_type'], ' ', $meta['pdo_type'], ' ', implode(',', $meta['flags']), "\n";
}

echo "-- picture and object fields\n";
$row = $db->query('SELECT photo, extra FROM Types WHERE ID = 1')->fetch(PDO::FETCH_NUM);
var_dump(substr($row[0], 1, 3), gettype($row[1]), strlen($row[1]) > 0);
foreach (['jpg', 'jpg png'] as $types) {
	$other = test_connect('', [PDO::FOURD_ATTR_PREFERRED_IMAGE_TYPES => $types]);
	var_dump(is_string($other->query('SELECT photo FROM Types WHERE ID = 1')->fetchColumn()));
}
unset($other);
$db->exec('DROP TABLE T_TYPES');
?>
--EXPECT--
array(11) {
  ["id"]=>
  int(-5)
  ["flag"]=>
  bool(true)
  ["tiny"]=>
  int(32000)
  ["huge"]=>
  int(9007199254740993)
  ["amount"]=>
  float(0.1)
  ["exact"]=>
  int(42)
  ["big_day"]=>
  string(10) "2024-02-29"
  ["span"]=>
  string(12) "08:30:15.250"
  ["code"]=>
  string(3) "abc"
  ["body"]=>
  string(9) "long text"
  ["raw"]=>
  string(6) "00ff10"
}
bool(true)
bool(false)
id VK_LONG 1 
flag VK_BOOLEAN 5 
tiny VK_WORD 1 
huge VK_LONG8 1 
amount VK_REAL 2 
exact VK_LONG8 1 
big_day VK_TIME 2 
span VK_DURATION 2 
code VK_STRING 2 
body VK_TEXT 2 
raw VK_BLOB 3 blob
-- picture and object fields
string(3) "PNG"
string(6) "string"
bool(true)
bool(false)
bool(true)
