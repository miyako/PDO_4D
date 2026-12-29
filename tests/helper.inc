<?php
/*
 * PDO_4D_TEST_DSN        run against this server (tests/fixture/serve.sh) instead of the recordings
 * PDO_4D_TEST_USER       default: Designer
 * PDO_4D_TEST_PASSWORD   default: empty
 * PDO_4D_TEST_RECORD=1   with a DSN: replace the recordings
 *
 * Run with -j1 when a server is involved: 4D locks its schema for CREATE TABLE.
 */
function test_dsn_part(string $name): ?string
{
	return preg_match("/[:;]$name=([^;]*)/", (string) getenv('PDO_4D_TEST_DSN'), $m) ? $m[1] : null;
}

/* Starts tests/server.php and returns its port. */
function test_server(array $arguments): int
{
	static $running = [];
	$command = [PHP_BINARY, '-n'];
	if ($arguments[0] === 'replay-tls' && !in_array('openssl', explode("\n", str_replace("\r", '', shell_exec(escapeshellarg(PHP_BINARY) . ' -n -m'))), true)) {
		array_push($command, '-d', 'extension_dir=' . ini_get('extension_dir'), '-d', 'extension=openssl');
	}
	array_push($command, __DIR__ . '/server.php', ...$arguments);
	$process = proc_open($command, [['pipe', 'r'], ['pipe', 'w']], $pipes);
	$port = (int) fgets($pipes[1]);
	$running[] = [$process, $pipes];
	register_shutdown_function(function () use ($process, $pipes, $arguments) {
		fclose($pipes[0]);
		if ($arguments[0] !== 'record') {
			proc_terminate($process);
		}
		proc_close($process);
	});
	return $port ?: exit('the test server did not start');
}

function test_dsn(): string
{
	static $dsn;
	if ($dsn) {
		return $dsn;
	}
	$recording = __DIR__ . '/recordings/' . basename($_SERVER['SCRIPT_NAME'], '.php') . '.txt';
	$live = getenv('PDO_4D_TEST_DSN');
	if ($live && !getenv('PDO_4D_TEST_RECORD')) {
		return $dsn = $live;
	}
	$port = $live
		? test_server(['record', $recording, test_dsn_part('host') ?? '127.0.0.1', test_dsn_part('port') ?? '19812'])
		: test_server(['replay', $recording]);
	return $dsn = "4D:host=127.0.0.1;port=$port;connect_timeout=10;read_timeout=20";
}

function test_user(): string
{
	return getenv('PDO_4D_TEST_USER') ?: 'Designer';
}

function test_connect(string $dsn_options = '', array $options = [], string $class = 'PDO'): PDO
{
	return new $class(test_dsn() . $dsn_options, test_user(), getenv('PDO_4D_TEST_PASSWORD') ?: '', $options);
}

function test_table(PDO $db, string $name, string $columns): void
{
	$db->exec("DROP TABLE IF EXISTS $name");
	$db->exec("CREATE TABLE $name ($columns)");
}

function test_attempt(callable $function): void
{
	try {
		$function();
		echo "no error\n";
	} catch (PDOException $e) {
		echo $e->errorInfo[0] ?? '-', ' ', $e->errorInfo[1] ?? '-', ' ', $e->errorInfo[2] ?? $e->getMessage(), "\n";
	} catch (Throwable $e) {
		echo get_class($e), ': ', $e->getMessage(), "\n";
	}
}
