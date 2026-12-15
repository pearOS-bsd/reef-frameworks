/* SPDX-License-Identifier: BSD-2-Clause
 * libobjc.R.dylib: the two names Reef's AppKit imports from libobjc that Apple's (and our) libobjc lacks.
 * They are debugging hooks of Reef's libobjc (retain tracing for a class name or a name prefix); here they do nothing.
 * The library re-exports /usr/lib/libobjc.A.dylib. */
#define PEAR_EXPORT __attribute__((visibility("default")))
PEAR_EXPORT void _reefTraceRetainsOf(const char *className) { (void)className; }
PEAR_EXPORT void _reefTraceRetainsOfPrefix(const char *prefix) { (void)prefix; }
