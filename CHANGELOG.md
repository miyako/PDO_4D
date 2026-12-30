# Changelog

## 1.1.1

- Outside of a transaction, an `INSERT` with several rows, `VALUES (1), (2)`,
  adds all of them or none, too. 1.1.0 left those before the error.

## 1.1.0

- A transaction begun with `START TRANSACTION` in SQL is protected like one begun
  with `beginTransaction()`: a statement that fails is undone alone.
  `inTransaction()`, `commit()` and `rollBack()` know of it as well.
- Outside of a transaction, `UPDATE`, `DELETE` and `INSERT ... SELECT` change all
  of their rows or none. 4D kept those changed before the error. This costs two
  more short requests for each of these statements.

What behaves differently:

- `beginTransaction()` after `START TRANSACTION` in SQL throws, as a transaction
  is active.
- `commit()` and `rollBack()` end all nested transactions.
- An error in a nested transaction undoes the outer one as well. Until that has
  been rolled back, other statements are refused with SQLSTATE `25P02`.

## 1.0.2

[SQLlib_4D](https://github.com/miyako/SQLlib_4D) 2.0.2:

- On macOS and Linux, connecting could corrupt memory when the PHP process had
  1024 or more files open.
- On Windows a refused connection is reported at once, not after the connect
  timeout.

## 1.0.1

**Update if you use transactions.** With 1.0.0 data could be stored for good
although `rollBack()` was called.

- When a statement fails, 4D usually ends the transaction without saying so.
  Whatever followed was stored at once, `rollBack()` succeeded without undoing
  it, and what had come before was lost even after `commit()`. This could also
  happen without a visible error, when the driver sent a statement a second time
  with converted values. Now an error undoes only the statement that failed; the
  transaction goes on until `commit()` or `rollBack()`. The price is two more
  short requests for each statement in a transaction after the first. See
  [Transactions](https://github.com/miyako/PDO_4D#transactions).
- [SQLlib_4D](https://github.com/miyako/SQLlib_4D) 2.0.1. Logging in is subject
  to the connect timeout; an error in a row, such as a division by zero, no
  longer costs the connection; `verify_full` works with IP addresses.

## 1.0.0

A new driver, written from scratch for PHP 8.1 to 8.6 on top of
[SQLlib_4D](https://github.com/miyako/SQLlib_4D) 2.0.0. It keeps the DSN, the
constants and the behaviour of PDO_4D 0.3 where they are visible to an
application; the differences are listed under
[Coming from PDO_4D 0.3](https://github.com/miyako/PDO_4D#coming-from-pdo_4d-03).

- Binaries for macOS (signed and notarized), Windows (signed) and Linux, NTS
  and, except on macOS, ZTS.
- TLS with optional verification of the server's certificate.
- Real parameters. The types 4D insists on are recovered from the PHP values,
  so `execute([...])` works the way it does with other drivers.
- `false`, integers and floats arrive as such; dates as `YYYY-MM-DD`.
- Results are fetched page by page, several can be open at once.
- Errors carry an SQLSTATE and 4D's own number.
- Connect and read timeouts, persistent connections, and `Pdo\Fourd` on PHP 8.4.
