---
title: "4D's SQL"
description: Where the SQL of 4D differs from what PHP developers expect.
---

- Column names come back in capitals unless you write `*` or give an alias:
  `SELECT name AS [name]`.
- Names are quoted with brackets, `[order date]`. Double quotes are an error.
- `COUNT(*)` can be `NULL` instead of 0 when nothing matches.
- One statement at a time. `lastInsertId()` is not available, as 4D has no
  equivalent.
- `rowCount()` works for SELECT as well.
- Rolling back the very first record a table ever had leaves that table
  unreadable (seen in 4D 21.2; an error of 4D, not of the driver).
