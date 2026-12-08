# app_device

Device services for the app: a short motor pulse on selection, the AI button
(back), the millisecond clock and settings in NVS (namespace `ptable`, key
`settings`, versioned blob). `app_device_start()` fills `app_ptable_hooks_t`.
