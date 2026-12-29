<?php
/*
 * Stands between the tests and a 4D SQL server.
 *
 *   php server.php record FILE HOST PORT   forwards to a real server and writes the conversation down
 *   php server.php replay FILE             plays the server's part from the file
 *   php server.php replay-tls FILE CERT    the same, inside TLS
 *
 * A recording is text: C (client) and S (server) lines with C-style escapes,
 * "--" between connections and "X" where the server hangs up by itself. When
 * replayed, the client has to send exactly what it sent when recorded.
 *
 * Prints the port it listens on and runs until its standard input closes.
 */
[, $mode, $file] = $argv;
$context = stream_context_create($mode === 'replay-tls' ? ['ssl' => ['local_cert' => $argv[3]]] : []);
$listener = stream_socket_server('tcp://127.0.0.1:0', $errno, $error, STREAM_SERVER_BIND | STREAM_SERVER_LISTEN, $context)
	or exit("cannot listen: $error\n");
echo substr(strrchr(stream_socket_get_name($listener, false), ':'), 1), "\n";

function read_recording(string $file): array
{
	$connections = [[]];
	foreach (file($file, FILE_IGNORE_NEW_LINES | FILE_SKIP_EMPTY_LINES) as $line) {
		$line = rtrim($line, "\r");
		if ($line === '--') {
			$connections[] = [];
		} elseif ($line[0] !== '#') {
			$connections[count($connections) - 1][] = [$line[0], stripcslashes(substr($line, 2))];
		}
	}
	return $connections;
}

function complain(string $message): void
{
	file_put_contents('php://stderr', "server.php: $message\n");
}

function send(mixed $stream, string $data): void
{
	while ($data !== '' && ($n = @fwrite($stream, $data)) > 0) {
		$data = substr($data, $n);
	}
}

/* Sends everything up to the next thing the client has to say. */
function play(array &$steps, mixed $client): bool
{
	while ($steps && $steps[0][0] !== 'C') {
		[$kind, $data] = array_shift($steps);
		if ($kind === 'X') {
			return false;
		}
		send($client, $data);
	}
	return true;
}

function replay(mixed $listener, string $file, bool $tls): void
{
	$connections = read_recording($file);
	$clients = [];
	while (true) {
		$read = array_merge([$listener, STDIN], array_column($clients, 'stream'));
		$write = $except = null;
		if (DIRECTORY_SEPARATOR === '\\') {
			unset($read[1]); /* pipes cannot be selected on Windows; the test kills us instead */
		}
		if (!stream_select($read, $write, $except, 60)) {
			return;
		}
		foreach ($read as $stream) {
			if ($stream === STDIN) {
				return;
			}
			if ($stream === $listener) {
				$client = stream_socket_accept($listener);
				if ($tls && !@stream_socket_enable_crypto($client, true, STREAM_CRYPTO_METHOD_TLS_SERVER)) {
					fclose($client);
					continue;
				}
				stream_set_blocking($client, false);
				$steps = array_shift($connections);
				if ($steps === null) {
					complain('one connection more than was recorded');
					fclose($client);
					continue;
				}
				$clients[(int) $client] = ['stream' => $client, 'steps' => $steps, 'seen' => ''];
				continue;
			}
			$state = &$clients[(int) $stream];
			$data = fread($stream, 65536);
			$open = !($data === '' || $data === false) || !feof($stream);
			if ($open && $data !== '') {
				$state['seen'] .= $data;
				while ($open && $state['seen'] !== '') {
					$expected = $state['steps'][0][1] ?? '';
					$have = min(strlen($expected), strlen($state['seen']));
					if ($have === 0 || strncmp($expected, $state['seen'], $have) !== 0) {
						complain("the client sent\n  " . addcslashes($state['seen'], "\0..\37\\\177..\377")
							. "\ninstead of\n  " . addcslashes($expected, "\0..\37\\\177..\377"));
						$open = false;
					} elseif ($have < strlen($expected)) {
						break;
					} else {
						$state['seen'] = substr($state['seen'], $have);
						array_shift($state['steps']);
						$open = play($state['steps'], $stream);
					}
				}
			}
			unset($state);
			if (!$open) {
				unset($clients[(int) $stream]);
				fclose($stream);
			}
		}
	}
}

function record(mixed $listener, string $file, string $host, int $port): void
{
	$logs = $peers = $streams = [];
	while (true) {
		$read = array_merge([$listener, STDIN], $streams);
		$write = $except = null;
		if (!stream_select($read, $write, $except, 60)) {
			break;
		}
		foreach ($read as $stream) {
			if ($stream === STDIN) {
				break 2;
			}
			if ($stream === $listener) {
				$client = stream_socket_accept($listener);
				$server = stream_socket_client("tcp://$host:$port") or exit(1);
				$n = count($logs);
				$logs[] = [];
				foreach ([[$client, $server, 'C'], [$server, $client, 'S']] as [$from, $to, $kind]) {
					stream_set_blocking($from, false);
					$streams[(int) $from] = $from;
					$peers[(int) $from] = [$to, $kind, $n];
				}
				continue;
			}
			if (!isset($streams[(int) $stream])) {
				continue;
			}
			[$to, $kind, $n] = $peers[(int) $stream];
			$data = fread($stream, 65536);
			if ($data === '' || $data === false) {
				if (feof($stream)) {
					unset($streams[(int) $stream], $streams[(int) $to]);
					fclose($to);
					fclose($stream);
				}
				continue;
			}
			$last = count($logs[$n]) - 1;
			if ($last >= 0 && $logs[$n][$last][0] === $kind) {
				$logs[$n][$last][1] .= $data;
			} else {
				$logs[$n][] = [$kind, $data];
			}
			stream_set_blocking($to, true);
			send($to, $data);
			stream_set_blocking($to, false);
		}
	}
	$connections = [];
	foreach ($logs as $log) {
		$text = '';
		foreach ($log as [$kind, $data]) {
			$text .= "$kind " . addcslashes($data, "\0..\37\\\177..\377") . "\n";
		}
		$connections[] = $text;
	}
	file_put_contents($file, implode("--\n", $connections));
}

if ($mode === 'record') {
	record($listener, $file, $argv[3], (int) $argv[4]);
} else {
	replay($listener, $file, $mode === 'replay-tls');
}
