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
