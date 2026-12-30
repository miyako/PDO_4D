/*
 * PDO_4D - PDO driver for the 4D SQL server.
 *
 * Copyright (c) 2026 Keisuke Miyako
 * SPDX-License-Identifier: MIT
 */
#ifndef PHP_PDO_4D_H
#define PHP_PDO_4D_H

#include "php.h"

#define PHP_PDO_4D_VERSION "1.1.0"

extern zend_module_entry pdo_4d_module_entry;
#define phpext_pdo_4d_ptr &pdo_4d_module_entry

#if defined(ZTS) && defined(COMPILE_DL_PDO_4D)
ZEND_TSRMLS_CACHE_EXTERN()
#endif

#endif /* PHP_PDO_4D_H */
