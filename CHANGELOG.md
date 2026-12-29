# Changelog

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
