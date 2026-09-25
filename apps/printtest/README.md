# printtest

Standalone GUI debug harness for the android.print port (Wave-1 cdprint surface:
PrintManager/Spooler/adapters/PrintedPdfDocument + a file-sink dummy PrintService).
Build with `bash build.sh -p x64 -b Debug -DCDROID_BUILD_PRINT=ON` (or add the
cache entry to an existing out dir) and run the `printtest` binary under X11
(`xdpyinfo` first; see the X11 tooling notes). Each button proves one path:
"Print PDF file" (PrintFileDocumentAdapter over a generated sample.pdf),
"Print rendered page" (an off-screen view tree drawn into a PrintedPdfDocument
page), "Dump jobs" (getPrintJobs + stateToString). Completed jobs land as
`/tmp/printtest/sink-<jobid>.pdf`; spooled documents under
`/tmp/printtest/print_jobs/`.
