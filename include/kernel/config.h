#ifndef KERNEL_CONFIG_H
#define KERNEL_CONFIG_H

#ifndef CONFIG_SELFTEST
#define CONFIG_SELFTEST 0
#endif

#ifndef CONFIG_PANIC_TEST
#define CONFIG_PANIC_TEST 0
#endif

#ifndef CONFIG_CANARY_TEST
#define CONFIG_CANARY_TEST 0
#endif

#ifndef CONFIG_COVERAGE
#define CONFIG_COVERAGE 0
#endif

#ifndef CONFIG_FUZZ
#define CONFIG_FUZZ 0
#endif

#ifndef KERNEL_BUILD_ID
#define KERNEL_BUILD_ID "m54-dev"
#endif

#ifndef KERNEL_BUILD_DATE
#define KERNEL_BUILD_DATE __DATE__ " " __TIME__
#endif

#endif /* KERNEL_CONFIG_H */
