/*
 * Copyright 2026 mali-g2-project
 * SPDX-License-Identifier: MIT
 */

/* Only in a driver built with PGO=generate (see android/pgo/README.md): writes out what the
 * instrumentation counted when debug.mesa.panvk.g2.pgo changes to "reset" or "write:<file>". An app
 * that is stopped from outside never gets to write it by itself. */

#include "panvk_g2_pgo.h"

#if defined(PANVK_G2_PGO_GENERATE) && defined(__ANDROID__)

#include <string.h>
#include <sys/system_properties.h>
#include <unistd.h>

#include "c11/threads.h"
#include "util/log.h"
#include "util/u_thread.h"

void __llvm_profile_reset_counters(void);
void __llvm_profile_set_filename(const char *name);
int __llvm_profile_write_file(void);

static int
pgo_thread(void *data)
{
   static char file[PROP_VALUE_MAX];
   char last[PROP_VALUE_MAX] = "";

   u_thread_setname("panvk-pgo");
   while (true) {
      char value[PROP_VALUE_MAX] = "";
      __system_property_get("debug.mesa.panvk.g2.pgo", value);
      if (strcmp(value, last)) {
         strcpy(last, value);
         if (!strcmp(value, "reset")) {
            __llvm_profile_reset_counters();
            mesa_logi("panvk pgo: counters reset");
         } else if (!strncmp(value, "write:", 6)) {
            strcpy(file, value + 6);
            __llvm_profile_set_filename(file);
            const int err = __llvm_profile_write_file();
            mesa_logi("panvk pgo: %s written to %s", err ? "NOT" : "counters", file);
         }
      }
      usleep(500000);
   }
   return 0;
}

static void
pgo_start(void)
{
   thrd_t thread;
   /* Nothing at exit: the file name is only known above. */
   __llvm_profile_set_filename("/dev/null");
   if (u_thread_create(&thread, pgo_thread, NULL) == thrd_success)
      thrd_detach(thread);
}

void
panvk_g2_pgo_init(void)
{
   static once_flag once = ONCE_FLAG_INIT;
   call_once(&once, pgo_start);
}

#else

void
panvk_g2_pgo_init(void)
{
}

#endif
