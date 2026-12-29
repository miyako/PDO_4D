---
title: Coming from PDO_4D 0.3
description: What changes for applications written for the PDO_4D of 2009.
---

DSNs, constants and named or positional parameters carry over. These differ:

- Numbers and booleans are no longer strings. `PDO::ATTR_STRINGIFY_FETCHES`
  turns them back.
- Dates are `2024-02-29` rather than `2024/02/29 00:00:00.000`, and times
  `08:30:00` rather than milliseconds. `PDO::FOURD_ATTR_LEGACY_DATETIME` brings
  the old forms back.
- NULL is `null`, not an empty string.
- Pictures come in the format they are stored in, not only if they are JPEG.
- mbstring is needed for character sets other than UTF-8 only.

To keep an old application's assumptions while you move it:

```php
$db = new PDO($dsn, $user, $password, [
    PDO::ATTR_STRINGIFY_FETCHES => true,
    PDO::FOURD_ATTR_LEGACY_DATETIME => true,
]);
```
