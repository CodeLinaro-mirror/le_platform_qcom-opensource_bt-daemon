AC_PREREQ(2.61)
AC_INIT([btdaemon], 1.0.0)
AM_INIT_AUTOMAKE([-Wall gnu subdir-objects foreign])
AM_MAINTAINER_MODE
AC_CONFIG_HEADER([config.h])
AC_CONFIG_MACRO_DIR([m4])

AC_PROG_CC
AM_PROG_CC_C_O
AC_PROG_CXX
AM_PROG_AS
AC_PROG_LIBTOOL
AC_PROG_AWK
AC_PROG_CPP
AC_PROG_INSTALL
AC_PROG_LN_S
AC_PROG_MAKE_SET
PKG_PROG_PKG_CONFIG

# Library configs
AC_ARG_WITH([common_includes],
      AC_HELP_STRING([--with-common-includes=@<:@dir@:>@],
         [Specify the location of the common headers]),
      [common_incdir=$withval],
      with_common_includes=no)

if test "x$with_common_includes" != "xno"; then
   CFLAGS="${CFLAGS} -I${common_incdir}"
fi

AC_ARG_WITH([chrome_includes],
      AC_HELP_STRING([--with-chrome-includes=@<:@dir@:>@],
         [Specify the location of the common headers]),
      [chrome_incdir=$withval],
      with_chrome_includes=no)

if test "x$with_chrome_includes" != "xno"; then
   CPPFLAGS="${CPPFLAGS} -I${chrome_incdir}"
   CFLAGS="${CFLAGS} -I${chrome_incdir}"
fi

AC_ARG_WITH([lib_path],
      AC_HELP_STRING([--with-lib-path=@<:@dir@:>@],
         [Specify the location of the libraries]),
      [std_libdir=$withval],
      with_lib_path=no)

if test "x$with_lib_path" != "xno"; then
   SYS_LIB=${std_libdir}
fi

AC_ARG_WITH([btobex],
     AC_HELP_STRING([--with-btobex],
        [enable btobex, building BT-APP which uses BTOBEX]))

AM_CONDITIONAL(USE_BT_OBEX, test "x${with_btobex}" = "xyes")

AC_ARG_ENABLE(target,
  [AS_HELP_STRING([--enable-target=TARGET], [Specify the target product to build])],
  [TARGET=$enableval],
  [TARGET=none]
)
AM_CONDITIONAL([AUDIO_HAL_SUPPORTED], [test "x$TARGET" = "xapq8009" -o "x$TARGET" = "xapq8017" -o "x$TARGET" = "xapq8096" -o "x$TARGET" = "xapq8053"])

PKG_CHECK_MODULES(SYSTEMD, libsystemdq, dummy=yes,
				AC_MSG_ERROR(libsystemdq is required))
SYSTEMD_CFLAGS="$SYSTEMD_CFLAGS"
SYSTEMD_LIBS="$SYSTEMD_LIBS"
AC_SUBST(SYSTEMD_CFLAGS)
AC_SUBST(SYSTEMD_LIBS)

AC_SUBST(SYS_LIB)
AC_SUBST([CFLAGS])
AC_SUBST([CC])
AC_CONFIG_FILES([Makefile\
    extension/Makefile\
    service/Makefile])
AC_OUTPUT
