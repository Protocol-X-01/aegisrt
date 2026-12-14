# AegisRT codelab: QNX 8.0 on QEMU

Build AegisRT for an x86_64 QNX 8.0 guest and review what a supervised worker recovery looks like. The [recorded guest check](qnx-supervisor-check.txt) verified that a disposable sleeping worker was replaced without restarting its supervisor. It did **not** verify the full application pipeline, startup readiness, or production recovery latency.

## 1. Prepare the toolchain and build

Install **QNX SDP 8.0** using QNX Software Center with your own QNX entitlement. On the Linux build host, load the environment script from your SDP installation (adjust the path if needed):

```sh
. "$HOME/qnx800/qnxsdp-env.sh"
qcc -V
```

Check that `gcc_ntox86_64` is listed. From the root of this repository, run:

```sh
make -C qnx
ls -l bin/supervisor
```

The [QNX Makefile](../qnx/Makefile) selects that target by default and places the binaries in the repository's `bin/` directory.

## 2. Prepare an isolated QEMU guest

Use a new directory for the guest build:

```sh
mkdir -p "$HOME/qnx-aegisrt-lab"
cd "$HOME/qnx-aegisrt-lab"
mkqnximage --type=qemu --arch=x86_64
```

Use the disk image, controller, and boot settings generated for **your** installation. See the [QNX image-building reference](https://www.qnx.com/developers/docs/8.0/com.qnx.doc.neutrino.utilities/topic/m/mkqnximage.html) for the supported host environment and file locations. Don't assume that the paths or boot arguments from another QNX image apply.

For this check, use a disposable disk overlay and access the guest through its serial console. When adapting the generated QEMU launch configuration, remove any explicit network devices, network backends, and port forwards; use [`-nic none`](https://www.qemu.org/docs/master/system/invocation.html#network-options) to disable the default virtual NIC. This lab does not require guest SSH, host port forwarding, or a bridge. Keep the original image unchanged. The recorded check used QEMU 11.1.3 with TCG, no guest network interfaces, and a read-only helper volume for its test files. The image-generation instructions here are a setup reference, not a second verified guest run.

## 3. Read the worker recovery result

The guest check used the QNX build of `supervisor` and a helper that did nothing but sleep. The supervisor launched the helper; after that helper alone was stopped, a different worker PID appeared under the original supervisor. In the [recorded output](qnx-supervisor-check.txt):

| What to check | Observed result |
| --- | --- |
| Supervisor stays running | PID `397330` |
| Only the test worker is replaced | PID `405525` → PID `454678` |
| Guest remains isolated | No network interfaces; helper volume read-only |

When reproducing the check in your own isolated guest, use a read-only helper volume with the QNX executable and a benign test worker, and record the supervisor and worker PIDs before and after stopping that worker. A restart message on its own is not a pass; check that the replacement worker exists and the supervisor PID did not change.

## Optional: full application demo layout

The [full demo script](../demo/run-demo.sh) is separate from the check above. Its guest layout must preserve these paths, with the binaries built for QNX and executable:

```text
aegisrt-demo/
  demo/run-demo.sh
  bin/track-manager
  bin/detector-service
  bin/frame-source
  bin/supervisor
```

The script uses Bash and guest process utilities. Copying binaries alone does not install the script or create this layout. This full demo has **not** been verified end to end in the guest. The [benchmark report](benchmark-report.md) records the host measurements separately.
