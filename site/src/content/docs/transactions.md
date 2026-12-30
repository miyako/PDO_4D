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
each statement, which costs two more short requests. PDO_4D 1.0.0 did not have
this protection.

It works the same for a transaction begun with `START TRANSACTION` in SQL, which
`inTransaction()`, `commit()` and `rollBack()` know of as well. (Up to 1.0.2 only
`beginTransaction()` was protected.)

## Nested transactions

You can begin further transactions within the first one in SQL. An error inside
such a nested one undoes everything, the outer one included, as 4D leaves no way
to keep the outer one safely. Until each has been rolled back, or you call
`rollBack()` once, every other statement is refused with SQLSTATE `25P02`, so
nothing is stored by accident. `commit()` and `rollBack()` end all of them.

## Outside a transaction

An `UPDATE`, a `DELETE` or an `INSERT` of several rows changes all of them or, if
it fails, none. By itself 4D keeps the rows it had changed before the error (seen
in 4D 21.2), so the driver puts a transaction around these statements. That
costs two more short requests, about a millisecond on the same computer. (Up to
1.0.2 the driver left such rows changed, and 1.1.0 did for `VALUES (1), (2)`.)

4D's own setting *SQL auto-commit* (`SQL Autocommit`) has a similar effect for
all SQL clients. You do not need it for PDO_4D, and it does not change what
happens inside a transaction. It is not `PDO::ATTR_AUTOCOMMIT` either.

## Keys that were refused

When an insert fails on a duplicate key inside a transaction, 4D 21.2 can go on
refusing that key, even after the row that has it is deleted. This is an error
of 4D. It applies to inserts of several rows as well, as the driver puts these
in a transaction. If you can, check for the key first.
