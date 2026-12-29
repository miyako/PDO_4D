--TEST--
TLS, with and without verification
--EXTENSIONS--
pdo
pdo_4d
openssl
--SKIPIF--
<?php
if (getenv('PDO_4D_TEST_DSN')) die('skip has a recording of its own');
?>
--FILE--
<?php
require __DIR__ . '/helper.inc';

/* A certificate authority and a certificate for "sql.example.test". */
$config = __DIR__ . '/015_tls.cnf';
file_put_contents($config, "[req]\ndistinguished_name=dn\n[dn]\n[ca]\nbasicConstraints=critical,CA:TRUE\n"
	. "[server]\nbasicConstraints=CA:FALSE\nsubjectAltName=DNS:sql.example.test\n");
$key_options = ['config' => $config, 'private_key_bits' => 2048, 'private_key_type' => OPENSSL_KEYTYPE_RSA, 'digest_alg' => 'sha256'];
$ca_key = openssl_pkey_new($key_options);
$ca = openssl_csr_sign(openssl_csr_new(['commonName' => 'PDO_4D test CA'], $ca_key, $key_options), null, $ca_key, 2, $key_options + ['x509_extensions' => 'ca'], 1);
$key = openssl_pkey_new($key_options);
$certificate = openssl_csr_sign(openssl_csr_new(['commonName' => 'sql.example.test'], $key, $key_options), $ca, $ca_key, 2, $key_options + ['x509_extensions' => 'server'], 2);
openssl_x509_export($ca, $ca_pem);
openssl_x509_export($certificate, $pem);
openssl_pkey_export($key, $key_pem, null, $key_options);
file_put_contents(__DIR__ . '/015_tls_ca.pem', $ca_pem);
file_put_contents(__DIR__ . '/015_tls.pem', $pem . $key_pem);

function try_tls(int $port, string $options): void
{
	echo $options, ': ';
	try {
		$db = new PDO("4D:host=127.0.0.1;port=$port;$options", test_user(), '');
		echo $db->getAttribute(PDO::FOURD_ATTR_TLS_ACTIVE) ? 'TLS ' : 'plain ',
			$db->query('SELECT label FROM Types WHERE ID = 1')->fetchColumn(), "\n";
	} catch (PDOException $e) {
		echo $e->errorInfo[0], ' ', $e->errorInfo[2], "\n";
	}
}

$recording = __DIR__ . '/recordings/015_tls.txt';
$port = test_server(['replay-tls', $recording, __DIR__ . '/015_tls.pem']);
chdir(__DIR__);
try_tls($port, 'sslmode=required');
try_tls($port, 'sslmode=preferred');
try_tls($port, 'sslmode=verify_ca;ssl_ca=015_tls_ca.pem');
try_tls($port, 'sslmode=verify_full;ssl_ca=015_tls_ca.pem;ssl_hostname=sql.example.test');
try_tls($port, 'sslmode=verify_full;ssl_ca=015_tls_ca.pem;ssl_hostname=other.example.test');
try_tls($port, 'sslmode=verify_full;ssl_ca=missing.pem;ssl_hostname=sql.example.test');
echo "-- a server without TLS\n";
try_tls(test_server(['replay', $recording]), 'sslmode=disabled');
?>
--CLEAN--
<?php
array_map('unlink', glob(__DIR__ . '/015_tls*.{pem,cnf}', GLOB_BRACE));
?>
--EXPECTF--
sslmode=required: TLS seed
sslmode=preferred: TLS seed
sslmode=verify_ca;ssl_ca=015_tls_ca.pem: TLS seed
sslmode=verify_full;ssl_ca=015_tls_ca.pem;ssl_hostname=sql.example.test: TLS seed
sslmode=verify_full;ssl_ca=015_tls_ca.pem;ssl_hostname=other.example.test: 08001 %s
sslmode=verify_full;ssl_ca=missing.pem;ssl_hostname=sql.example.test: 08001 %s
-- a server without TLS
sslmode=disabled: plain seed
