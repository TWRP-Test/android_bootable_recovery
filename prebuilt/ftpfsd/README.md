# Read-only FTP and FTPS storage

FTP storage is disabled by default. To enable it on an arm64 device, provide a
static AArch64 daemon at `prebuilt/ftpfsd/arm64/ftpfsd` and set these flags in the
device `BoardConfig.mk`:

```make
TW_INCLUDE_WIFI := true
TW_INCLUDE_FTPFS := true
```

Use a `vendor/twrp` revision whose `config/BoardConfigSoong.mk` exports
`TW_INCLUDE_FTPFS`, `TW_INCLUDE_WIFI`, and `TARGET_ARCH` to Soong.

The daemon must implement the version 1 control protocol in
[session_wire.h](../../ftpfs/session_wire.h). Recovery starts it with
`--conf=<path> --session-fd=3 -f` and passes the FUSE descriptor over a Unix
socket. Recovery owns mounting and teardown. The session uses a private
configuration file and attaches the read-only volume under
`/linkerconfig/twrp-ftp/volume` after the FUSE health check succeeds.

Open **Advanced → Network storage** to connect. Enable Wi-Fi first. FTPS
verifies the server certificate and hostname. An optional absolute local CA
file can add a trust anchor. The file manager browses the volume in a worker.
The service does not support FTP uploads or using FTP as a backup destination.
