#pragma once

// The options of a border router with a screen, the sources read them from the build otherwise.
// SIMULATOR_THREAD_FTD set when building makes it a Thread device instead
#define CONFIG_OPENTHREAD_ENABLED 1
#ifndef SIMULATOR_THREAD_FTD
#define CONFIG_OPENTHREAD_BORDER_ROUTER 1
#endif
