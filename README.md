# PDO_4D

A [PDO](https://www.php.net/pdo) driver for the SQL server built into
[4D](https://www.4d.com). It lets PHP 8.1 to 8.6 query a 4D database like any
other.

```php
$db = new PDO('4D:host=127.0.0.1;port=19812', 'Designer', 'secret');

$statement = $db->prepare('SELECT ID, name FROM Customers WHERE city = :city AND active = :active');
$statement->execute(['city' => 'Paris', 'active' => true]);
foreach ($statement as $row) {
    echo $row['ID'], ' ', $row['NAME'], "\n";
}
```

This is a new implementation, on top of [SQLlib_4D](https://github.com/miyako/SQLlib_4D),
of the driver that Alexandre Morgaut, Sergiy Temnikov, Laurent Esnault and
Stephane Planquart published [on PECL in 2009](https://pecl.php.net/package/PDO_4D)
for PHP 5.

Website: https://miyako.github.io/PDO_4D/

## Installing

Download the archive for your PHP from the
[latest release](https://github.com/miyako/PDO_4D/releases/latest). The names
say what they are for: `php -i | grep -E "Thread Safety|Architecture"` tells you
which one you need.

| System | PHP | Archives |
| --- | --- | --- |
| macOS 13 or later, Apple silicon and Intel | 8.2 to 8.6, NTS | `…_php8.4-arm64-darwin-bsdlibc-nts.zip`. Signed and notarized |
| Windows x64 | 8.2 to 8.6, NTS and TS | `…-8.4-nts-vs17-x86_64.zip`. Signed |
| Linux with glibc 2.36 or later, x86_64 and arm64 | 8.2 to 8.6, NTS and ZTS | `…_php8.4-x86_64-linux-glibc-nts.zip`. Needs OpenSSL 3 |

Put `pdo_4d.so` or `php_pdo_4d.dll` into the directory that
`php -r 'echo ini_get("extension_dir");'` prints, and enable it in `php.ini`
after `pdo`. (The Windows archives hold the same DLL a second time under a long
name, for the PIE installer; you do not need it.)

```ini
extension=pdo_4d
```

`php --ri pdo_4d` should now describe the driver.

On the 4D side, start the SQL server (*Run > Start SQL Server*, or at startup in
the database settings) and allow the user to connect.

### From source

```sh
git clone --recurse-submodules https://github.com/miyako/PDO_4D
cd PDO_4D
phpize
./configure              # finds OpenSSL with pkg-config
make && make test && sudo make install
```

`--with-pdo-4d-openssl=DIR` links the static libraries of an OpenSSL prefix, and
`--without-pdo-4d-openssl` builds without TLS. Alpine Linux and PHP 8.1 have no
binaries but build this way.

## Connecting

`4D:` followed by any of these, separated by semicolons:

| Key | Default | |
| --- | --- | --- |
| `host` | `localhost` | |
| `port` | `19812` | |
| `user`, `password` | | The constructor's arguments win |
| `charset` | `UTF-8` | Any other needs the mbstring extension |
| `connect_timeout` | `30` | Seconds. `PDO::ATTR_TIMEOUT` and the `pdo_4d.timeout` INI setting do the same |
| `read_timeout` | `0` | Seconds to wait for an answer; 0 waits forever |
| `page_size` | `100` | Rows fetched at a time |
| `image_types` | | Formats wanted for pictures, such as `png jpg`. 4D returns NULL for a picture stored in none of them. By default pictures come as they are stored |
| `sslmode` | `disabled` | `disabled`, `preferred`, `required`, `verify_ca` or `verify_full` |
| `ssl_ca`, `ssl_cert`, `ssl_key` | | PEM files. `ssl_ca` defaults to the `openssl.cafile` INI setting |
| `ssl_hostname` | `host` | The name to expect in the certificate |
| `dbname` | | Accepted and ignored: a server has one database |

**The password and all data travel unencrypted unless `sslmode` says
otherwise.** Only `verify_full` proves that the server is yours; `required`
encrypts but accepts any certificate, `preferred` falls back to plain text.

### Attributes

| `PDO::` | `Pdo\Fourd::` (PHP 8.4) | |
| --- | --- | --- |
| `FOURD_ATTR_CHARSET` | `ATTR_CHARSET` | Also per statement |
| `FOURD_ATTR_PREFERRED_IMAGE_TYPES` | `ATTR_PREFERRED_IMAGE_TYPES` | Constructor only |
| `FOURD_ATTR_PAGE_SIZE` | `ATTR_PAGE_SIZE` | |
| `FOURD_ATTR_READ_TIMEOUT` | `ATTR_READ_TIMEOUT` | |
| `FOURD_ATTR_LEGACY_DATETIME` | `ATTR_LEGACY_DATETIME` | Dates as PDO_4D 0.3 wrote them |
| `FOURD_ATTR_TLS_ACTIVE` | `ATTR_TLS_ACTIVE` | Read only |

## Types

| 4D | PHP |
| --- | --- |
| Boolean | `bool` |
| Integer, Long Integer, Integer 64 bits | `int` |
| Real | `float` |
| Alpha, Text, UUID | `string` |
| Date | `string`, `2024-02-29`, with the time after a space if there is one |
| Time | `string`, `08:30:00`, with milliseconds if there are any |
| BLOB, Picture | `string` of bytes |
| Object | `string` of bytes, in 4D's own binary format |

4D does not convert between text and numbers: `WHERE id = '1'` is an error on
its own. Parameters mostly spare you that. `execute()` sends integers, floats,
booleans and `null` as what they are. For a string that looks like a number, and
a number compared with text, the driver tries the other form when 4D rejects the
first. Use `bindValue()` with `PDO::PARAM_LOB` for binary data, and with
`PDO::PARAM_BOOL` when a boolean arrives as `0` or `1`.

## What to know about 4D's SQL

- Column names come back in capitals unless you write `*` or give an alias:
  `SELECT name AS [name]`.
- Names are quoted with brackets, `[order date]`. Double quotes are an error.
- `COUNT(*)` can be `NULL` instead of 0 when nothing matches.
- One statement at a time. `lastInsertId()` is not available, as 4D has no
  equivalent.
- `rowCount()` works for SELECT as well.
- If the first record a table ever had is read inside the transaction that
  added it, and then rolled back, 4D 21 cannot read the table (error 1220)
  until another record is added. This is an error of 4D, not of the driver.

## Transactions

A statement that fails inside a transaction is undone alone. The transaction goes
on, and you decide whether to call `commit()` or `rollBack()`:

```php
$db->beginTransaction();
try {
    $db->exec("INSERT INTO Orders (ID) VALUES (1)");
    $db->exec("INSERT INTO Lines (ID, order_ID) VALUES (1, 1)");
    $db->commit();
} catch (PDOException $e) {
    $db->rollBack();
    throw $e;
}
```

4D itself ends the transaction at most errors, without saying so, and stores
what follows at once. The driver prevents that with a nested transaction around
each statement, which costs two more short requests. PDO_4D 1.0.0 did not have
this protection.

It works the same for a transaction begun with `START TRANSACTION` in SQL, which
`inTransaction()`, `commit()` and `rollBack()` know of as well. (Up to 1.0.2 only
`beginTransaction()` was protected.)

### Nested transactions

You can begin further transactions within the first one in SQL. An error inside
such a nested one undoes everything, the outer one included, as 4D leaves no way
to keep the outer one safely. Until each has been rolled back, or you call
`rollBack()` once, every other statement is refused with SQLSTATE `25P02`, so
nothing is stored by accident. `commit()` and `rollBack()` end all of them.

### Outside a transaction

An `UPDATE`, a `DELETE` or an `INSERT` of several rows changes all of them or, if
it fails, none. By itself 4D keeps the rows it had changed before the error (seen
in 4D 21.2), so the driver puts a transaction around these statements. That
costs two more short requests, about a millisecond on the same computer. (Up to
1.0.2 the driver left such rows changed, and 1.1.0 did for `VALUES (1), (2)`.)

4D's own setting *SQL auto-commit* (`SQL Autocommit`) has a similar effect for
all SQL clients. You do not need it for PDO_4D, and it does not change what
happens inside a transaction. It is not `PDO::ATTR_AUTOCOMMIT` either.

### Keys that were refused

When an insert fails on a duplicate key inside a transaction, 4D 21.2 can go on
refusing that key, even after the row that has it is deleted. This is an error
of 4D. It applies to inserts of several rows as well, as the driver puts these
in a transaction. If you can, check for the key first.

## Errors

`PDOException::$errorInfo` holds the SQLSTATE, 4D's error number and a message:

| SQLSTATE | 4D | |
| --- | --- | --- |
| `28000` | 1105 | Wrong user name or password |
| `08001`, `08S01` | | Could not connect; connection lost |
| `42601` | 1301 | Syntax error, often a reserved word that needs brackets |
| `42S02`, `42S22` | 1101, 1102 | No such table, no such column |
| `HY004` | 1108 | Incompatible types |
| `23000` | 1248 | Duplicate value |

After `08S01` the connection is closed; open a new one.

## Coming from PDO_4D 0.3

DSNs, constants and named or positional parameters carry over. These differ:

- Numbers and booleans are no longer strings. `PDO::ATTR_STRINGIFY_FETCHES`
  turns them back.
- Dates are `2024-02-29` rather than `2024/02/29 00:00:00.000`, and times
  `08:30:00` rather than milliseconds. `PDO::FOURD_ATTR_LEGACY_DATETIME` brings
  the old forms back.
- NULL is `null`, not an empty string.
- Pictures come in the format they are stored in, not only if they are JPEG.
- mbstring is needed for character sets other than UTF-8 only.

## Developing

`make test` replays recorded conversations with a real 4D, so it needs no
server. To run against 4D itself, start the test database and point the tests at
it:

```sh
tests/fixture/serve.sh "/Applications/4D 21.2/4D.app/Contents/MacOS/4D"
PDO_4D_TEST_DSN='4D:host=127.0.0.1;port=19822' make test TESTS="-j1 tests"
```

`PDO_4D_TEST_RECORD=1` in addition replaces the recordings.

A release is a manual run of the *Release* workflow on `main` with the version
from `php_pdo_4d.h`. Windows files are signed through
[4d-windows-signing](https://github.com/miyako/4d-windows-signing).

## License

[MIT](LICENSE). The binaries include software under other licences, see
[THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).
