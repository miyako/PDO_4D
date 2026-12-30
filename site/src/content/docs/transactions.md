---
title: Transactions
description: What happens when a statement fails inside a transaction.
---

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
each statement, which costs two more short requests. It can only do so for
transactions begun with `beginTransaction()`, not for those begun with
`START TRANSACTION` in SQL. PDO_4D 1.0.0 did not have this protection.

## Outside a transaction

By default an `UPDATE` that fails halfway, for instance at a division by zero in
the third row, leaves the rows before it changed (seen in 4D 21.2). Either use a
transaction and call `rollBack()` after an error, or turn on *SQL auto-commit* in
the settings of the database or once in 4D:

```
SET DATABASE PARAMETER(SQL Autocommit; 1)
```

4D then puts each `SELECT`, `INSERT`, `UPDATE` and `DELETE` that is not in a
transaction into one of its own.
This applies to all SQL clients of the database and is
[remembered](https://developer.4d.com/docs/commands/set-database-parameter). It
does not change what happens inside a transaction, and it is not
`PDO::ATTR_AUTOCOMMIT`: PDO's statements do not wait for a `commit()` either way.
