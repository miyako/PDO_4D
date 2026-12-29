---
title: Errors
description: SQLSTATEs and 4D error numbers in PDO_4D.
---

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

```php
try {
    $db->exec("INSERT INTO Customers (ID, name) VALUES (1, 'Ada')");
} catch (PDOException $e) {
    [$sqlstate, $code, $message] = $e->errorInfo;
    if ($sqlstate !== '23000') {
        throw $e;
    }
    // ID 1 is taken
}
```
