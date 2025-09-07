/*
 make0.h - stage0 make

 Copyright 2025 Mr. Walls <reactive-firewall@users.noreply.github.com>

 Licensed under the Apache License, Version 2.0 (the "License");
 you may not use this file except in compliance with the License.
 You may obtain a copy of the License at

 https://github.com/reactive-firewall/NullForge?tab=Apache-2.0-1-ov-file

 Unless required by applicable law or agreed to in writing, software
 distributed under the License is distributed on an "AS IS" BASIS,
 WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 See the License for the specific language governing permissions and
 limitations under the License.

 Created by Mr. Walls on 2025.08.31.
 */

#ifndef NULFORGE_H
#if defined(__clang__) && __clang__
#pragma mark - NullForgeHeader
#endif /* !__clang__ */
///Defined whenever ``make0.h`` is imported.
#define NULFORGE_H "make0.h"

#if defined(__has_include)
#if defined(__clang__) && __clang__
#pragma mark -
#pragma mark Imports
#endif /* !__clang__ */

#if defined(Compat_h)
#if defined(XCMB_USE_STD_LOG)
#define HAVE_STDIO_H XCMB_USE_STD_LOG
#if defined(XCMB_USE_STD_LOG)
#define HAVE_STDLIB_H XCMB_USE_STD_LIB
#endif /* !defined(XCMB_USE_STD_LOG) */
#endif /* !defined(XCMB_USE_STD_LIB) */
#endif /* !defined(Compat_h) */

#if __has_include(<stdio.h>)
#ifndef HAVE_STDIO_H
#import <stdio.h>
#define HAVE_STDIO_H 1
#if __has_include(<stdlib.h>)
#ifndef HAVE_STDLIB_H
#import <stdlib.h>
#define HAVE_STDLIB_H 1
#else
#warning Use of stdio without stdlib is unusual. Compiler Gods Help You.
#define HAVE_STDLIB_H 0
#endif /* !HAVE_STDLIB_H */
#endif /* !__has_include(<stdlib.h>) */
#else
#define HAVE_STDIO_H 0
#define HAVE_STDLIB_H 0
#endif /* !HAVE_STDIO_H */
#endif /* !__has_include(<stdio.h>) */

#if __has_include(<string.h>)
#include <string.h>
#define HAVE_STRING_H 1
#endif /* !__has_include(<string.h>) */

#if __has_include(<sys/stat.h>)
#include <sys/stat.h>
#define HAVE_SYS_STAT_H 1
#endif /* !__has_include(<stat.h>) */

#if __has_include(<unistd.h>)
#include <unistd.h>
#define HAVE_UNISTD_H 1
#endif /* !__has_include(<unistd.h>) */

#if __has_include(<errno.h>)
#include <errno.h>
#define HAVE_ERRNO_H 1
#endif /* !__has_include(<errno.h>) */

#if __has_include(<sys/wait.h>)
#include <sys/wait.h>
#define HAVE_SYS_WAIT_H 1
#endif /* !__has_include(<sys/wait.h>) */

#else /* no __has_include: include and assume availability */

/* If any header macros are missing, try to include them unconditionally to
 produce a diagnostic early. This keeps behavior consistent for compilers
 without __has_include. */
#ifndef HAVE_STDIO_H
#include <stdio.h>
#define HAVE_STDIO_H 1
#endif /* !HAVE_STDIO_H */

#ifndef HAVE_STDLIB_H
#include <stdlib.h>
#define HAVE_STDLIB_H 1
#endif /* !HAVE_STDLIB_H */

#ifndef HAVE_STRING_H
#include <string.h>
#define HAVE_STRING_H 1
#endif /* !HAVE_STRING_H */

#ifndef HAVE_SYS_STAT_H
#include <sys/stat.h>
#define HAVE_SYS_STAT_H 1
#endif /* !HAVE_SYS_STAT_H */

#ifndef HAVE_UNISTD_H
#include <unistd.h>
#define HAVE_UNISTD_H 1
#endif /* !HAVE_UNISTD_H */

#ifndef HAVE_ERRNO_H
#include <errno.h>
#define HAVE_ERRNO_H 1
#endif /* !HAVE_ERRNO_H */

#ifndef HAVE_SYS_WAIT_H
#include <sys/wait.h>
#define HAVE_SYS_WAIT_H 1
#endif /* !HAVE_SYS_WAIT_H */

#endif /* !defined(__has_include) */


#define MAX_LINE 2048
#define MAX_RULES 512
#define MAX_DEPS 128
#define MAX_VARS 256
#define MAX_RECIPES 16
#define SHELL_DEF "/bin/bash"

typedef struct {
	char *name;
	char *value;
} var_t;

typedef struct {
	char *pattern;     /* NULL for normal rule; non-NULL for pattern rule (e.g., "%.o") */
	char *target;
	int phony;
	int n_deps;
	char *deps[MAX_DEPS];
	int n_recipes;
	char *recipes[MAX_RECIPES]; /* multiple lines */
} rule_t;

#endif /* NULFORGE_H */
