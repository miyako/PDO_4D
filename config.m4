PHP_ARG_ENABLE([pdo-4d],
  [whether to enable the PDO driver for 4D],
  [AS_HELP_STRING([--enable-pdo-4d],
    [PDO: 4D SQL server support])],
  [yes])

PHP_ARG_WITH([pdo-4d-openssl],
  [for OpenSSL (TLS support in PDO_4D)],
  [AS_HELP_STRING([[--with-pdo-4d-openssl[=DIR]]],
    [PDO_4D: TLS support. DIR is an OpenSSL prefix whose static libraries are
     linked in; without DIR, OpenSSL is found with pkg-config])],
  [yes],
  [no])

if test "$PHP_PDO_4D" != "no"; then
  PHP_CHECK_PDO_INCLUDES

  pdo_4d_lib=third_party/SQLlib_4D/lib4d_sql
  dnl The extension is either built with phpize or as a part of PHP.
  if test -f "$abs_srcdir/pdo_4d.map"; then
    pdo_4d_srcdir=$abs_srcdir
  else
    pdo_4d_srcdir=$abs_srcdir/ext/pdo_4d
  fi
  if test ! -f "$pdo_4d_srcdir/$pdo_4d_lib/fourd.h"; then
    AC_MSG_ERROR([$pdo_4d_lib is missing; run: git submodule update --init])
  fi
  pdo_4d_defs="-DZEND_ENABLE_STATIC_TSRMLS_CACHE=1"

  if test "$PHP_PDO_4D_OPENSSL" = "yes"; then
    PKG_CHECK_MODULES([PDO_4D_OPENSSL], [openssl >= 1.1.1])
    PHP_EVAL_INCLINE([$PDO_4D_OPENSSL_CFLAGS])
    PHP_EVAL_LIBLINE([$PDO_4D_OPENSSL_LIBS], [PDO_4D_SHARED_LIBADD])
    pdo_4d_defs="$pdo_4d_defs -DFOURD_WITH_TLS=1"
  elif test "$PHP_PDO_4D_OPENSSL" != "no"; then
    if test ! -f "$PHP_PDO_4D_OPENSSL/lib/libssl.a"; then
      AC_MSG_ERROR([$PHP_PDO_4D_OPENSSL/lib/libssl.a not found])
    fi
    PHP_ADD_INCLUDE([$PHP_PDO_4D_OPENSSL/include], [1])
    PDO_4D_SHARED_LIBADD="$PHP_PDO_4D_OPENSSL/lib/libssl.a $PHP_PDO_4D_OPENSSL/lib/libcrypto.a $PDO_4D_SHARED_LIBADD"
    pdo_4d_defs="$pdo_4d_defs -DFOURD_WITH_TLS=1"
  fi

  dnl Export nothing but get_module. The names in the client library and in a
  dnl static OpenSSL are common enough to clash with those of the host process:
  dnl base64_encode, for one, exists in macOS as well.
  if test "$ext_shared" != "no"; then
    case $host_alias in
      *darwin*)
        PDO_4D_SHARED_LIBADD="$PDO_4D_SHARED_LIBADD -Wl,-exported_symbol,_get_module" ;;
      *linux*|*bsd*)
        PDO_4D_SHARED_LIBADD="$PDO_4D_SHARED_LIBADD -Wl,--version-script=$pdo_4d_srcdir/pdo_4d.map" ;;
    esac
  fi
  PHP_SUBST([PDO_4D_SHARED_LIBADD])

  PHP_NEW_EXTENSION([pdo_4d],
    [pdo_4d.c src/pdo_4d_driver.c src/pdo_4d_sql.c src/pdo_4d_statement.c \
     $pdo_4d_lib/base64.c $pdo_4d_lib/communication.c $pdo_4d_lib/fourd.c \
     $pdo_4d_lib/fourd_interne.c $pdo_4d_lib/fourd_type.c \
     $pdo_4d_lib/sqlstate.c $pdo_4d_lib/utils.c],
    [$ext_shared],,
    [$pdo_4d_defs -I@ext_srcdir@/$pdo_4d_lib])
  PHP_ADD_BUILD_DIR([$ext_builddir/src])
  PHP_ADD_BUILD_DIR([$ext_builddir/$pdo_4d_lib])
  PHP_ADD_EXTENSION_DEP(pdo_4d, pdo)
fi
