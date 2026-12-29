/*
 * PDO_4D - module entry.
 *
 * Copyright (c) 2026 Keisuke Miyako
 * SPDX-License-Identifier: MIT
 */
#include "src/pdo_4d_int.h"
#include "php_ini.h"
#include "ext/standard/info.h"
#include "php_pdo_4d.h"

#if defined(ZTS) && defined(COMPILE_DL_PDO_4D)
ZEND_TSRMLS_CACHE_DEFINE()
#endif

PHP_INI_BEGIN()
	PHP_INI_ENTRY("pdo_4d.timeout", "30", PHP_INI_ALL, NULL)
PHP_INI_END()

static const struct {
	const char *name; /* on Pdo\Fourd; PDO has the same with a FOURD_ prefix */
	zend_long value;
} pdo_4d_constants[] = {
	{"ATTR_CHARSET", PDO_4D_ATTR_CHARSET},
	{"ATTR_PREFERRED_IMAGE_TYPES", PDO_4D_ATTR_PREFERRED_IMAGE_TYPES},
	{"ATTR_PAGE_SIZE", PDO_4D_ATTR_PAGE_SIZE},
	{"ATTR_READ_TIMEOUT", PDO_4D_ATTR_READ_TIMEOUT},
	{"ATTR_TLS_ACTIVE", PDO_4D_ATTR_TLS_ACTIVE},
	{"ATTR_LEGACY_DATETIME", PDO_4D_ATTR_LEGACY_DATETIME},
};

static PHP_MINIT_FUNCTION(pdo_4d)
{
	size_t i;
#if PHP_VERSION_ID >= 80400
	zend_class_entry ce, *driver_ce;

	INIT_NS_CLASS_ENTRY(ce, "Pdo", "Fourd", NULL);
	driver_ce = zend_register_internal_class_ex(&ce, php_pdo_get_dbh_ce());
	driver_ce->ce_flags |= ZEND_ACC_NOT_SERIALIZABLE;
#endif

	REGISTER_INI_ENTRIES();
	if (php_pdo_register_driver(&pdo_4d_driver) == FAILURE) {
		return FAILURE;
	}
	for (i = 0; i < sizeof(pdo_4d_constants) / sizeof(pdo_4d_constants[0]); i++) {
		char name[64];
		int length = snprintf(name, sizeof(name), "FOURD_%s", pdo_4d_constants[i].name);

		zend_declare_class_constant_long(php_pdo_get_dbh_ce(), name, (size_t)length, pdo_4d_constants[i].value);
#if PHP_VERSION_ID >= 80400
		zend_declare_class_constant_long(driver_ce, pdo_4d_constants[i].name,
			strlen(pdo_4d_constants[i].name), pdo_4d_constants[i].value);
#endif
	}
#if PHP_VERSION_ID >= 80400
	return php_pdo_register_driver_specific_ce(&pdo_4d_driver, driver_ce);
#else
	return SUCCESS;
#endif
}

static PHP_MSHUTDOWN_FUNCTION(pdo_4d)
{
	php_pdo_unregister_driver(&pdo_4d_driver);
	UNREGISTER_INI_ENTRIES();
	return SUCCESS;
}

static PHP_RINIT_FUNCTION(pdo_4d)
{
#if defined(ZTS) && defined(COMPILE_DL_PDO_4D)
	ZEND_TSRMLS_CACHE_UPDATE();
#endif
	return SUCCESS;
}

static PHP_MINFO_FUNCTION(pdo_4d)
{
	php_info_print_table_start();
	php_info_print_table_row(2, "PDO Driver for 4D", "enabled");
	php_info_print_table_row(2, "Driver version", PHP_PDO_4D_VERSION);
	php_info_print_table_row(2, "Client library", "lib4d_sql " FOURD_VERSION_STRING);
#ifdef FOURD_WITH_TLS
	php_info_print_table_row(2, "TLS support", "enabled");
#else
	php_info_print_table_row(2, "TLS support", "disabled");
#endif
	php_info_print_table_end();
	DISPLAY_INI_ENTRIES();
}

static const zend_module_dep pdo_4d_deps[] = {
	ZEND_MOD_REQUIRED("pdo")
	ZEND_MOD_OPTIONAL("mbstring")
	ZEND_MOD_END
};

zend_module_entry pdo_4d_module_entry = {
	STANDARD_MODULE_HEADER_EX,
	NULL,
	pdo_4d_deps,
	"pdo_4d",
	NULL,
	PHP_MINIT(pdo_4d),
	PHP_MSHUTDOWN(pdo_4d),
	PHP_RINIT(pdo_4d),
	NULL,
	PHP_MINFO(pdo_4d),
	PHP_PDO_4D_VERSION,
	STANDARD_MODULE_PROPERTIES
};

#ifdef COMPILE_DL_PDO_4D
ZEND_GET_MODULE(pdo_4d)
#endif
