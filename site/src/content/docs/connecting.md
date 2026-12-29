---
title: Connect
description: DSN keys, TLS and attributes of the PDO driver for 4D.
---

On the 4D side, start the SQL server (*Run > Start SQL Server*, or at startup in
the database settings) and allow the user to connect. Then, in PHP:

```php
$db = new PDO('4D:host=127.0.0.1;port=19812', 'Designer', 'secret');
```

## DSN keys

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

## Encryption

**The password and all data travel unencrypted unless `sslmode` says
otherwise.** Only `verify_full` proves that the server is yours; `required`
encrypts but accepts any certificate, `preferred` falls back to plain text.

## Attributes

| `PDO::` | `Pdo\Fourd::` (PHP 8.4) | |
| --- | --- | --- |
| `FOURD_ATTR_CHARSET` | `ATTR_CHARSET` | Also per statement |
| `FOURD_ATTR_PREFERRED_IMAGE_TYPES` | `ATTR_PREFERRED_IMAGE_TYPES` | Constructor only |
| `FOURD_ATTR_PAGE_SIZE` | `ATTR_PAGE_SIZE` | |
| `FOURD_ATTR_READ_TIMEOUT` | `ATTR_READ_TIMEOUT` | |
| `FOURD_ATTR_LEGACY_DATETIME` | `ATTR_LEGACY_DATETIME` | Dates as PDO_4D 0.3 wrote them |
| `FOURD_ATTR_TLS_ACTIVE` | `ATTR_TLS_ACTIVE` | Read only |

```php
$db = new PDO(
    '4D:host=sql.example.com;sslmode=verify_full;ssl_ca=/etc/ssl/company-ca.pem',
    'reports', $password,
);
```
