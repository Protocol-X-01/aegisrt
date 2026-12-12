# AegisRT — QNX 8.0 on QEMU: build & run codelab

Reproducible procedure to build a QNX 8.0 target in QEMU and run AegisRT on it.
This is the "Best use of QNX-specific Technologies" / "Best Codelab" track: it
names the QNX version, the target, and the toolchain, and it is the path used to
produce the Milestone 1 (live QNX IPC + supervision) and Milestone 4 (end-to-end
grid-search) numbers.

> **Honesty note.** Two of the steps below are *verified on this host* (QEMU, KVM,
> SLIRP, the kernel/bridge finding). The `mkqnximage` image-build and the exact
> QEMU disk/kernel paths are *confirmed against QNX's QNX 8.0 docs* but can only be
> executed once QNX SDP 8.0 is installed (license-gated). Where a value must be
> read off the installed SDP, it is marked **confirm**.

---

## 0. Host prerequisites (this machine)

| item | state on this host | why it matters |
|---|---|---|
| QEMU | `qemu-system-x86_64` **11.1.3** (installed) | QNX recommends QEMU ≥ 10; 11 is newer, all options available |
| KVM | `/dev/kvm` present, world-writable | hardware virt (fast), no group change needed |
| libvirt | installed, `libvirtd` active | needed for the standard `mkqnximage` bridge path |
| bridge-utils / dnsmasq / net-tools | installed | bridge + DHCP for the libvirt `default` network |
| kernel modules | **running kernel `7.3.6-arch1-1` has none** | see §0.1 — this is the one host quirk |

### 0.1 The bridge quirk (and the two ways around it)

`CONFIG_BRIDGE=m` in this kernel, but the running kernel `7.3.6-arch1-1` has an
**empty** `/lib/modules/7.3.6-arch1-1/`. The `linux` package is at `7.3.6.arch1-2`
with modules in `/lib/modules/7.3.6-arch1-2/` (20 entries, includes `bridge`). The
host was updated to `-2` but **not rebooted**, so the running `-1` kernel cannot
load `bridge` (module vermagic must match the running kernel exactly).

Consequence: `ip link add type bridge` → "Unknown device type", and
`virsh net-start default` → "Unable to create bridge virbr0: Package not installed".

Two ways forward:

- **Path A — SLIRP user-mode networking (no reboot, works now).** QEMU's built-in
  `user` netdev (SLIRP) needs no bridge and no libvirt. This is the primary path
  for this host. See §3a.
- **Path B — standard libvirt bridge (after a reboot).** Reboot into the `-2`
  kernel, `modprobe bridge`, `virsh net-start default`, then `mkqnximage --run`
  works out of the box. See §3b. A reboot is disruptive to any running session, so
  it is the fallback, not the default.

---

## 1. Install QNX SDP 8.0

1. License is attached to the account (non-commercial, from qnx.com/getqnx).
2. Download the **QNX Software Center (QSC)** for Linux, run the installer:
   ```
   cd ~/Downloads && chmod +x qnx-setup-*-linux.run && ./qnx-setup-*-linux.run
   ```
3. In QSC: **Add Installation → QNX Software Development Platform 8.0**. Default
   install dir is `~/qnx800`.
   - *Disk note:* the SDP is multi-GB. If `~` is tight, install to the
     `ProtocolData` drive and symlink, e.g. install to
     `/run/media/protocolx/ProtocolData/qnx800` then
     `sudo ln -s /run/media/protocolx/ProtocolData/qnx800 ~/qnx800`.
4. Load the environment (every new terminal):
   ```
   source ~/qnx800/qnxsdp-env.sh
   ```
   This sets `QNX_HOST`, `QNX_TARGET`, and puts `qcc`/`mkqnximage` on `PATH`.
5. **Confirm** the toolchain and the x86_64 target:
   ```
   qcc -V
   ```
   Expected (QNX 8.0): `gcc_ntox86_64 (default)`, plus `gcc_ntoaarch64le`,
   `gcc_ntox86_64_cxx/_gpp`. **The x86_64 target is `gcc_ntox86_64`** — there is no
   `gcc_nto-le` target (that name was a mistake in an earlier draft of the
   Makefile and has been corrected).

---

## 2. Build the QNX image

`mkqnximage` (ships with the SDP) generates a QNX VM image. It writes to the
current directory.

```
mkdir -p ~/qnx-target && cd ~/qnx-target
mkqnximage --type=qemu --arch=x86_64
```

This produces (paths **confirm** against the installed SDP):

- `output/disk-qemu.vmdk` — the QNX root filesystem disk
- `output/ifs.bin` — the QNX kernel image (booted via QEMU `-kernel`)

Defaults: 8 vCPUs, 4 GB RAM. For AegisRT (three small C services) 2–4 vCPUs and
1–4 GB is plenty; raise RAM only if a build inside the target needs it.

---

## 3. Boot the target

**Machine type:** QNX's QEMU image boots as `x86pc` (the i440fx `pc` machine),
confirmed by the boot banner `QNX noname 8.0.0 ... x86pc x86_64`. Use the default
machine (do **not** force `q35`).

**KVM:** add `-enable-kvm` (QEMU auto-enables it when `/dev/kvm` is present). Use
`-cpu max` (or `-cpu host`) to expose the host CPU features.

### 3a. Path A — SLIRP user-mode networking (primary, no reboot)

No bridge, no libvirt. QEMU's `user` netdev gives the guest a NAT'd network and
forwards host port 3333 → guest port 22 (SSH).

```
cd ~/qnx-target
qemu-system-x86_64 \
  -enable-kvm -cpu max -smp 4 -m 4G \
  -drive file=output/disk-qemu.vmdk,if=ide \
  -netdev user,id=n0,hostfwd=tcp::3333-:22 \
  -device virtio-net-pci,netdev=n0 \
  -kernel output/ifs.bin \
  -nographic
```

- The terminal becomes the serial console. Wait for `Startup complete`.
- **Confirm** the disk/kernel paths and the exact net device against what
  `mkqnximage` generated (QNX 8.0 uses `virtio-net-pci`; if the image expects
  `e1000`, swap the `-device`).
- SSH in from a second terminal:
  ```
  ssh -p 3333 root@localhost      # password: root
  ```
- Stop: `Ctrl+A` then `X` in the console.

### 3b. Path B — standard libvirt bridge (after reboot into the `-2` kernel)

```
# one-time, after reboot:
sudo modprobe bridge
sudo virsh net-start default
sudo virsh net-autostart default

cd ~/qnx-target
mkqnximage --run          # boots on the libvirt default network
```

- Guest IP is on `192.168.122.x` (read it with `ifconfig` in the console, or
  `mkqnximage --getip` from another terminal).
- SSH: `ssh root@192.168.122.<n>` (password `root`).
- Stop: `Ctrl+A` `X`, or `mkqnximage --stop` from `~/qnx-target`.

---

## 4. Build & run AegisRT on the target

Cross-compile on the host (this is the QNX build evidence), then copy and run:

```
# host: build the five services for x86_64 QNX
cd ~/Projects/aegisrt
make -C qnx                 # qcc -Vgcc_ntox86_64 -> bin/{track-manager,detector-service,frame-source,sensor-replay,supervisor}

# host: copy to the target (Path A uses -P 3333; Path B uses the 192.168.122.x IP)
scp -P 3333 bin/track-manager bin/detector-service bin/frame-source \
            bin/sensor-replay bin/supervisor root@localhost:/root/

# target: run the full-pipeline fault-injection demo
ssh -p 3333 root@localhost
cd /root && ./demo/run-demo.sh
```

`run-demo.sh` starts `track-manager` + `detector-service`, then a `supervisor` that
owns the `frame-source` worker; it injects a worker fault and shows recovery with the
grid search planner active. The portable cores (`grid-search`, `detector`) can also be
cross-compiled for the target to get the **QNX end-to-end** number (Milestone 4),
distinct from the host-core figures in `docs/benchmark-report.md`.

---

## 5. Troubleshooting

| symptom | cause | fix |
|---|---|---|
| `virsh net-start default` → "Unable to create bridge virbr0: Package not installed" | running kernel has no `bridge` module (empty `/lib/modules/<running-kernel>/`) | reboot into the kernel whose modules are installed, then `modprobe bridge`; **or** use Path A (SLIRP) |
| `qcc: unknown target 'gcc_nto-le'` | wrong target name | use `gcc_ntox86_64` (the x86_64 default); verify with `qcc -V` |
| QEMU slow | KVM not engaged | ensure `-enable-kvm` and `/dev/kvm` is accessible; drop `-cpu max` to `-cpu host` |
| guest never gets an IP (Path B) | libvirt `default` network down | `sudo virsh net-start default` |
| `mkqnximage` not found | SDP env not loaded | `source ~/qnx800/qnxsdp-env.sh` in that terminal |

---

## 6. What is verified vs. pending

- **Verified on this host:** QEMU 11.1.3, KVM (`/dev/kvm`), SLIRP `user` netdev
  parses and QEMU runs, libvirt installed, the kernel/bridge finding and its two
  workarounds.
- **Confirmed against QNX 8.0 docs, pending SDP install:** `mkqnximage` image
  build, exact `output/` disk/kernel paths, the `x86pc` machine type, and the
  end-to-end AegisRT run on the target.
