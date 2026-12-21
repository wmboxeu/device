# wmbus_common and wmbus_radio: local copy

`wmbus_common` (meter drivers from wmbusmeters) and `wmbus_radio` (radio handling) are an unmodified copy
from https://github.com/SzczepanLeon/esphome-components.

- Commit: `1bf773840746e08f0a10b4f4fe0aee87bc66d3d5` (2026-12-16, "Merge pull request #501 from initdch/fix-compact5-3byte-energy").
- Copied directories: `components/wmbus_common`, `components/wmbus_radio` (141 files, `git archive` of that commit).
- Local changes (record every fix made in these directories here: file, what and why, so it is not lost on update):
  - `wmbus_common/driver_wme5.cpp`: removed `addDetection(MANUFACTURER_QDS, 0x07, 0x1a)`. The same combination exists in
    `driver_qwater.cpp`; the conflict calls `error()` in a static initializer before the ESPHome logger exists,
    and the firmware panics with "Load access fault" on every boot (2026-12-19). `wme5` is still selectable by name.

## License

The driver code comes from wmbusmeters (Fredrik Öhrström and contributors) and carries the
GNU GPL v3 or later license in its headers. Firmware containing this code and distributed as a `.bin` (the installer on the website)
is subject to the same license as when downloaded from GitHub: the source must be available to recipients.

## Updating

From Git Bash, in the project directory (replace `SHA` with the new commit):

```bash
SHA=1bf773840746e08f0a10b4f4fe0aee87bc66d3d5
rm -rf components/wmbus_common components/wmbus_radio
MSYS_NO_PATHCONV=1 docker run --rm -v "$(pwd -W)":/config --entrypoint sh ghcr.io/esphome/esphome:2026.11.1 -c \
  "git clone -q https://github.com/SzczepanLeon/esphome-components.git /tmp/r && \
   git -C /tmp/r archive $SHA components/wmbus_common components/wmbus_radio | tar -x -C /config"
```

Then: re-apply the local changes listed above, update the commit in this file, run `bash tools/test-host.sh`
and `bash tools/compile.sh`.
