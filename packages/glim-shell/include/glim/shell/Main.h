#pragma once

// The app's entry point: `GLIM_APP_MAIN(argc, argv) { ... }`. Android's
// NativeActivity glue calls glim_app_main; every other shell runs main.
#if defined(__ANDROID__)
#define GLIM_APP_MAIN(argc, argv) extern "C" int glim_app_main(int argc, char** argv)
#else
#define GLIM_APP_MAIN(argc, argv) int main(int argc, char** argv)
#endif
