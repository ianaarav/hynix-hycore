/*
 * Tiny native driver image for the WINDRV loader test.
 * It has no imports and its DriverEntry is not called by HyNIX yet.
 * Build: tools\mkwintest.bat
 */
void DriverEntry(void *driver_object, void *registry_path)
{
  (void)driver_object;
  (void)registry_path;
}
