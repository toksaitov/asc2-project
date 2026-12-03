/* Read by the linker beside the SDK's own script (CMakeLists.txt): the
   firmware must end below the image that the bridge keeps in its flash and
   the disk after it, which bridge.c places by DISK_SECS and gives here as
   bridge_kept_off, an offset in the flash. A write of the disk or of the kept
   image would erase the firmware otherwise. */
ASSERT(__flash_binary_end - 0x10000000 <= bridge_kept_off,
       "the firmware reaches into the kept image and the disk: build it with fewer DISK_SECS")
