---
title: Types and parameters
description: How 4D fields arrive in PHP, and how PHP values reach 4D.
---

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
