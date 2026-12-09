#ifndef DOCK_NOTIFY_H
#define DOCK_NOTIFY_H
/* Display/GPU initialization completed; also valid for headless waiting. */
void dock_notify_ready(void);
/* Called from the USB reader, never from decode/audio or a timer thread. */
void dock_notify_progress(double monotonic_seconds);
#endif
