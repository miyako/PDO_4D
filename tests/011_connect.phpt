--TEST--
Connecting
--EXTENSIONS--
pdo
pdo_4d
--FILE--
<?php
require __DIR__ . '/helper.inc';
foreach (['port=0', 'port=x', 'connect_timeout=0', 'page_size=0', 'read_timeout=-1', 'sslmode=maybe', "image_types=png\r\nX"] as $option) {
	test_attempt(fn () => new PDO("4D:host=127.0.0.1;$option", 'a', 'b'));
}
$server = stream_socket_server('tcp://127.0.0.1:0');
$port = substr(strrchr(stream_socket_get_name($server, false), ':'), 1);
fclose($server);
try {
	new PDO("4D:host=127.0.0.1;port=$port", 'a', 'b');
} catch (PDOException $e) {
	echo $e->errorInfo[0], ' ', strtok($e->errorInfo[2], ':'), "\n";
}
test_attempt(fn () => new PDO(test_dsn(), 'nobody', 'wrong'));
$db = new PDO(test_dsn() . ';user=' . test_user() . ';dbname=ignored');
var_dump($db->query('SELECT label FROM Types WHERE ID = 1')->fetchColumn());
?>
--EXPECT--
HY000 0 Invalid port in the DSN: expected a number from 1 to 65535
HY000 0 Invalid port in the DSN: expected a number from 1 to 65535
HY000 0 Invalid connect_timeout in the DSN: expected a number from 1 to 2147483
HY000 0 Invalid page_size in the DSN: expected a number from 1 to 2147483647
HY000 0 Invalid read_timeout in the DSN: expected a number from 0 to 2147483
HY000 0 Invalid sslmode in the DSN: expected disabled, preferred, required, verify_ca or verify_full
HY000 0 Invalid preferred image types: expected names separated by spaces, such as "png jpg"
08001 cannot connect to 127.0.0.1
28000 1105 Failed to authenticate.
string(4) "seed"
