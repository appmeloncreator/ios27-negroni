// SPDX-License-Identifier: BSD-2-Clause-Patent
// NegroniUsbLog: the kernel log, live over USB while iPadOS boots.
//
// A minimal USB 2.0 device on the SM8450 primary DWC3 (core 0x0a600000, Qualcomm glue 0x0a6f8800, femto HS PHY
// 0x088e3000) that enumerates as a CDC-ACM serial port (1209:0001, product "negroni iPadOS kernel log"). macOS needs
// no driver: the port appears as /dev/cu.usbmodem*, and scripts/negroni-usblog.sh records it. The message buffer is
// streamed from its oldest byte, then every new byte, on bulk IN endpoint 0x81. Polled from a kernel thread (event
// buffer interrupts masked), so it needs no interrupt wiring and keeps working while the rest of IOKit is busy.
//
// Bring-up follows mainline Linux v6.12: sm8450.dtsi (usb_1 / usb_1_hsphy), gcc-sm8450.c (USB30_PRIM GDSC, branch
// clocks, BCRs), phy-qcom-snps-femto-v2.c (qcom_snps_hsphy_init), dwc3-qcom.c (UTMI as PIPE clock, VBUS override)
// and drivers/usb/dwc3 (core soft reset, event buffer, ep0 control state machine, DEPCMD/TRB formats). The USB 3 PHY
// is not touched: the controller runs high speed only. DMA (stream 0x0 on apps_smmu) gets the same stage 1 bypass
// bank that ShengUfs gives UFS (SmmuTakeover.h), and every DMA buffer is uncached, as the master is not coherent.
//
// Boot arguments: negroni-usblog=0 turns it off; negroni-usblog-phy=0 skips the PHY reset and init (keeps what the
// bootloader left). Every step prints a "UsbLog:" line on the screen, so a failure is visible without the link.
#include "../drivers/ShengUfs/SmmuTakeover.h"
#include <IOKit/IOBufferMemoryDescriptor.h>

extern "C" vm_offset_t ml_io_map(vm_offset_t, vm_size_t);

namespace {
namespace ul {
constexpr uint64_t kCore = 0x0a600000, kQscratch = 0x0a6f8800, kGcc = 0x00100000, kPhy = 0x088e3000, kSmmu = 0x15000000;
constexpr uint32_t kGccSize = 0x1f0000;
constexpr uint16_t kStream = 0x0;

volatile uint8_t *core, *qs, *gcc, *phy;
uint8_t *dma;           // uncached, physically contiguous
uint64_t dmaPa;
constexpr uint32_t kDmaBytes = 0x10000, kEvt = 0x0, kEvtBytes = 0x1000, kTrb0 = 0x1000, kTrbBulk = 0x1040, kSetup = 0x1100,
                   kEp0Buf = 0x1200, kBulk = 0x2000, kBulkBytes = 0x8000;
uint32_t evtPos;
volatile uint32_t state;  // 0 off, 1 running, 2 failed
const char *failure;

inline uint32_t r32(volatile uint8_t *b, uint32_t o) { return *(volatile uint32_t *)(b + o); }
inline void w32(volatile uint8_t *b, uint32_t o, uint32_t v) { *(volatile uint32_t *)(b + o) = v; __builtin_arm_dsb(0xf); }
inline void rmw(volatile uint8_t *b, uint32_t o, uint32_t clear, uint32_t set) { w32(b, o, (r32(b, o) & ~clear) | set); }
bool waitBits(volatile uint8_t *b, uint32_t o, uint32_t mask, uint32_t want, uint32_t us)
{
    for (uint32_t i = 0; i < us; i++) { if ((r32(b, o) & mask) == want) return true; IODelay(1); }
    return false;
}

// ---- clocks and resets (gcc-sm8450.c) ----
bool clocksOn(void)
{
    // USB30_PRIM_GDSC: SW_COLLAPSE (bit 0) off, then PWR_ON (bit 31).
    rmw(gcc, 0x49004, 1u, 0);
    if (!waitBits(gcc, 0x49004, 1u << 31, 1u << 31, 10000)) { failure = "USB30_PRIM GDSC did not power on"; return false; }
    static const uint32_t branches[] = {0x49084 /* cfg_noc axi */, 0x49018 /* master */, 0x49088 /* aggre axi */,
                                        0x49020 /* sleep */, 0x49024 /* mock_utmi */, 0x9c010 /* usb3_0 clkref */};
    for (uint32_t off : branches) rmw(gcc, off, 0, 1u);
    for (uint32_t off : branches) {
        if (off == 0x9c010) continue;   // CLKREF_EN has no CLK_OFF status bit
        if (!waitBits(gcc, off, 1u << 31, 0, 10000)) {
            printf("UsbLog: clock 0x%x still off (0x%08x)\n", off, r32(gcc, off));
            failure = "USB branch clock off"; return false;
        }
    }
    return true;
}

void pulse(uint32_t bcr) { rmw(gcc, bcr, 0, 1u); IODelay(150); rmw(gcc, bcr, 1u, 0); IODelay(150); }

// ---- femto v2 HS PHY (qcom_snps_hsphy_init, without board tuning overrides) ----
void phyInit(void)
{
    pulse(0x22000);   // GCC_QUSB2PHY_PRIM_BCR
    rmw(phy, 0x94, 0, 1u << 1);          // CFG0: UTMI_PHY_CMN_CTRL_OVERRIDE_EN
    rmw(phy, 0x50, 0, 1u << 1);          // UTMI_CTRL5: POR
    rmw(phy, 0x54, 7u << 4, 0);          // HS_PHY_CTRL_COMMON0: FSEL = 0 (19.2 MHz)
    rmw(phy, 0x58, 0, 1u << 5);          // COMMON1: PLLBTUNE
    rmw(phy, 0xa0, 3u, 2u);              // REFCLK_CTRL: REFCLK_SEL_DEFAULT
    rmw(phy, 0x58, 0, 1u << 4);          // COMMON1: VBUSVLDEXTSEL0
    rmw(phy, 0x60, 0, 1u);               // HS_PHY_CTRL1: VBUSVLDEXT0
    rmw(phy, 0x5c, 0, 1u);               // COMMON2: VREGBYPASS
    rmw(phy, 0x64, 0, (1u << 3) | (1u << 2));   // HS_PHY_CTRL2: USB2_SUSPEND_N_SEL | USB2_SUSPEND_N
    rmw(phy, 0x3c, 0, 1u);               // UTMI_CTRL0: SLEEPM
    rmw(phy, 0x54, 1u << 2, 0);          // COMMON0: SIDDQ off
    rmw(phy, 0x50, 1u << 1, 0);          // UTMI_CTRL5: POR off
    rmw(phy, 0x64, 1u << 3, 0);          // HS_PHY_CTRL2: SUSPEND_N_SEL off
    rmw(phy, 0x94, 1u << 1, 0);          // CFG0: override off
}

// ---- DWC3 endpoint commands ----
bool depcmd(unsigned ep, uint32_t cmd, uint32_t p0, uint32_t p1, uint32_t p2)
{
    const uint32_t base = 0xc800 + ep * 0x10;
    w32(core, base + 0x0, p2); w32(core, base + 0x4, p1); w32(core, base + 0x8, p0);
    w32(core, base + 0xc, cmd | (1u << 10));
    if (!waitBits(core, base + 0xc, 1u << 10, 0, 5000)) { printf("UsbLog: DEPCMD %x ep%u timed out\n", cmd & 0xf, ep); return false; }
    uint32_t status = (r32(core, base + 0xc) >> 12) & 0xf;
    if (status) printf("UsbLog: DEPCMD %x ep%u status %u\n", cmd & 0xf, ep, status);
    return !status;
}
// type: 0 control, 2 bulk, 3 interrupt. phys = (number << 1) | in. Events: XferComplete, plus XferNotReady on ep0.
bool epConfig(unsigned phys, unsigned type, unsigned mps, unsigned interval, bool modify)
{
    uint32_t p0 = (type << 1) | (mps << 3) | ((phys & 1) ? ((phys >> 1) << 17) : 0) | (modify ? (2u << 30) : 0);
    uint32_t p1 = (1u << 8) | (phys <= 1 ? (1u << 10) : 0) | (phys << 25) | (interval ? ((interval - 1) << 16) : 0);
    return depcmd(phys, 0x1, p0, p1, 0) && (modify || depcmd(phys, 0x2, 1, 0, 0));
}
struct Trb { volatile uint32_t lo, hi, size, ctrl; };
Trb *trb(uint32_t off) { return (Trb *)(dma + off); }
bool startXfer(unsigned phys, uint32_t trbOff, uint32_t buf, uint32_t len, uint32_t type)
{
    Trb *t = trb(trbOff);
    t->lo = (uint32_t)(dmaPa + buf); t->hi = (uint32_t)((dmaPa + buf) >> 32); t->size = len;
    t->ctrl = type | (1u << 1) /* LST */ | (1u << 11) /* IOC */ | 1u /* HWO */;
    __builtin_arm_dsb(0xf);
    uint64_t a = dmaPa + trbOff;
    return depcmd(phys, 0x6, (uint32_t)(a >> 32), (uint32_t)a, 0);
}
constexpr uint32_t kSetupT = 2u << 4, kStatus2 = 3u << 4, kStatus3 = 4u << 4, kData = 5u << 4, kNormal = 1u << 4;

// ---- descriptors ----
const uint8_t devDesc[18] = {18, 1, 0x00, 0x02, 0x02, 0x00, 0x00, 64, 0x09, 0x12, 0x01, 0x00, 0x00, 0x01, 1, 2, 3, 1};
const uint8_t cfgDesc[67] = {
    9, 2, 67, 0, 2, 1, 0, 0x80, 50,
    9, 4, 0, 0, 1, 0x02, 0x02, 0x00, 0,                 // interface 0: CDC communication, ACM
    5, 0x24, 0x00, 0x10, 0x01,                           // header
    5, 0x24, 0x01, 0x00, 1,                              // call management
    4, 0x24, 0x02, 0x02,                                 // ACM: line coding + serial state
    5, 0x24, 0x06, 0, 1,                                 // union: 0 controls 1
    7, 5, 0x82, 0x03, 16, 0, 9,                          // EP2 IN interrupt
    9, 4, 1, 0, 2, 0x0a, 0x00, 0x00, 0,                  // interface 1: CDC data
    7, 5, 0x81, 0x02, 0x00, 0x02, 0,                     // EP1 IN bulk 512
    7, 5, 0x01, 0x02, 0x00, 0x02, 0};                    // EP1 OUT bulk 512
const char *const strings[] = {nullptr, "UniXNU", "negroni iPadOS kernel log", "negroni"};
uint8_t lineCoding[7] = {0x00, 0xc2, 0x01, 0x00, 0, 0, 8};   // 115200 8N1 (informational only)

// ---- ep0 control state machine (drivers/usb/dwc3/ep0.c, reduced) ----
enum { kWaitSetup, kWaitData, kWaitStatus } ep0;
bool statusIn, statusReady, pendingAddress, configured, wantConfigure;
unsigned newAddress;

void armSetup(void) { ep0 = kWaitSetup; statusReady = false; startXfer(0, kTrb0, kSetup, 8, kSetupT); }
void stall(void) { depcmd(0, 0x4, 0, 0, 0); armSetup(); }
// Three-stage transfers end with STATUS3, two-stage ones with STATUS2; IN status runs on physical endpoint 1.
bool threeStage;
void startStatus(void) { startXfer(statusIn ? 1 : 0, kTrb0, kEp0Buf, 0, threeStage ? kStatus3 : kStatus2); }

bool configureData(void)
{
    if (!depcmd(0, 0x9 | (2u << 16), 0, 0, 0)) return false;   // DEPSTARTCFG, transfer resources from index 2
    bool ok = epConfig(2, 2, 512, 0, false) && epConfig(3, 2, 512, 0, false) && epConfig(5, 3, 16, 9, false);
    if (ok) w32(core, 0xc720, r32(core, 0xc720) | (1u << 2) | (1u << 3) | (1u << 5));
    return ok;
}

void handleSetup(void)
{
    const uint8_t *s = dma + kSetup;
    const uint8_t type = s[0], req = s[1];
    const uint16_t value = (uint16_t)(s[2] | (s[3] << 8)), length = (uint16_t)(s[6] | (s[7] << 8));
    uint8_t *buf = dma + kEp0Buf;
    int in = -1;   // bytes to send, or -1 for no IN data stage
    bool outData = false;
    if ((type & 0x60) == 0) {
        switch (req) {
        case 6: {   // GET_DESCRIPTOR
            const uint8_t kind = value >> 8, idx = value & 0xff;
            if (kind == 1) { memcpy(buf, devDesc, sizeof devDesc); in = sizeof devDesc; }
            else if (kind == 2) { memcpy(buf, cfgDesc, sizeof cfgDesc); in = sizeof cfgDesc; }
            else if (kind == 3 && idx == 0) { buf[0] = 4; buf[1] = 3; buf[2] = 0x09; buf[3] = 0x04; in = 4; }
            else if (kind == 3 && idx < 4) {
                const char *t = strings[idx]; unsigned n = 0;
                while (t[n] && n < 60) { buf[2 + 2 * n] = (uint8_t)t[n]; buf[3 + 2 * n] = 0; n++; }
                buf[0] = (uint8_t)(2 + 2 * n); buf[1] = 3; in = buf[0];
            } else if (kind == 6) { stall(); return; }   // no device qualifier: high speed only
            else { stall(); return; }
            break;
        }
        case 5: newAddress = value & 0x7f; rmw(core, 0xc700, 0x7fu << 3, newAddress << 3); pendingAddress = true; break;
        case 9: wantConfigure = value == 1; break;          // SET_CONFIGURATION
        case 8: buf[0] = configured ? 1 : 0; in = 1; break;  // GET_CONFIGURATION
        case 0: buf[0] = 0; buf[1] = 0; in = 2; break;       // GET_STATUS
        case 1: case 3: case 11: break;                      // CLEAR/SET_FEATURE, SET_INTERFACE: accept
        default: stall(); return;
        }
    } else if ((type & 0x60) == 0x20) {   // CDC class requests
        if (req == 0x20) outData = true;                                         // SET_LINE_CODING
        else if (req == 0x21) { memcpy(buf, lineCoding, 7); in = 7; }            // GET_LINE_CODING
        else if (req != 0x22) { stall(); return; }                               // SET_CONTROL_LINE_STATE: accept
    } else { stall(); return; }

    if (in >= 0) {
        if (in > length) in = length;
        statusIn = false; threeStage = true; ep0 = kWaitData;
        startXfer(1, kTrb0, kEp0Buf, (uint32_t)in, kData);
    } else if (outData && length) {
        statusIn = true; threeStage = true; ep0 = kWaitData;
        startXfer(0, kTrb0, kEp0Buf, 64, kData);   // OUT lengths are whole packets
    } else {
        statusIn = true; threeStage = false; ep0 = kWaitStatus;
        if (statusReady) startStatus();
    }
}

// ---- bulk streaming of the message buffer ----
bool bulkBusy, firstSend = true;
int readX;
uint32_t sentBytes;

uint32_t collect(uint8_t *out, uint32_t room)
{
    struct msgbuf *m = msgbufp;
    if (!m || m->msg_magic != MSG_MAGIC || !m->msg_bufc || m->msg_size <= 0) return 0;
    const int size = m->msg_size, x = m->msg_bufx;
    uint32_t n = 0;
    if (firstSend) {   // the whole buffer once, from its oldest byte
        firstSend = false; readX = x;
        static const char hello[] = "==== NegroniUsbLog: kernel message buffer ====\r\n";
        for (const char *c = hello; *c; c++) out[n++] = (uint8_t)*c;
        for (int i = 0; i < size && n < room; i++) { char c = m->msg_bufc[(x + i) % size]; if (c) out[n++] = (uint8_t)c; }
        return n;
    }
    while (readX != x && n < room) {
        char c = m->msg_bufc[readX];
        readX = (readX + 1) % size;
        if (c) out[n++] = (uint8_t)c;
    }
    return n;
}

void pump(void)
{
    if (!configured || bulkBusy) return;
    uint32_t n = collect(dma + kBulk, kBulkBytes);
    if (!n) return;
    if (startXfer(3, kTrbBulk, kBulk, n, kNormal)) { bulkBusy = true; sentBytes += n; }
}

// ---- events ----
void deviceEvent(uint32_t ev)
{
    switch ((ev >> 8) & 0xf) {
    case 0: printf("UsbLog: disconnected\n"); configured = false; bulkBusy = false; break;
    case 1:   // USB reset
        rmw(core, 0xc700, 0x7fu << 3, 0); configured = false; bulkBusy = false;
        break;
    case 2: {   // connect done
        uint32_t speed = r32(core, 0xc70c) & 7;
        printf("UsbLog: connected, speed %u (0 = high, 1 = full)\n", speed);
        epConfig(0, 0, 64, 0, true); epConfig(1, 0, 64, 0, true);
        break;
    }
    default: break;
    }
}

void endpointEvent(uint32_t ev)
{
    const unsigned phys = (ev >> 1) & 0x1f, kind = (ev >> 6) & 0xf, status = (ev >> 12) & 0xf;
    if (phys == 3 && kind == 1) { bulkBusy = false; return; }
    if (phys > 1) return;
    if (kind == 3) {   // XferNotReady
        if ((status & 3) == 2) {   // control status phase requested
            statusReady = true;
            if (ep0 == kWaitStatus) startStatus();
        }
        return;
    }
    if (kind != 1) return;   // XferComplete
    if (ep0 == kWaitSetup) { handleSetup(); return; }
    if (ep0 == kWaitData) {
        if ((dma + kSetup)[1] == 0x20) memcpy(lineCoding, dma + kEp0Buf, 7);
        ep0 = kWaitStatus;
        if (statusReady) startStatus();
        return;
    }
    // status stage done
    if (pendingAddress) { pendingAddress = false; printf("UsbLog: address %u\n", newAddress); }
    if (wantConfigure && !configured) {
        wantConfigure = false;
        configured = configureData();
        printf("UsbLog: configured %s\n", configured ? "yes, streaming the kernel log" : "FAILED");
    }
    armSetup();
}

void poll(void)
{
    uint32_t count = r32(core, 0xc40c) & 0xfffc;
    while (count) {
        uint32_t ev = *(volatile uint32_t *)(dma + kEvt + evtPos);
        evtPos = (evtPos + 4) % kEvtBytes;
        count -= 4;
        w32(core, 0xc40c, 4);
        if (ev & 1) { if (((ev >> 1) & 0x7f) == 0) deviceEvent(ev); }
        else endpointEvent(ev);
    }
    pump();
}

void worker(void *, wait_result_t)
{
    for (;;) { poll(); IOSleep(2); }
}

bool bringUp(bool doPhy)
{
    core = (volatile uint8_t *)ml_io_map(kCore, 0xd000);
    qs = (volatile uint8_t *)ml_io_map(kQscratch, 0x400);
    gcc = (volatile uint8_t *)ml_io_map(kGcc, kGccSize);
    phy = (volatile uint8_t *)ml_io_map(kPhy, 0x400);
    volatile uint8_t *smmu = (volatile uint8_t *)ml_io_map(kSmmu, 0xd0000);
    if (!core || !qs || !gcc || !phy || !smmu) { failure = "MMIO map failed"; return false; }
    printf("UsbLog: as left by the bootloader: GDSC 0x%08x master clock 0x%08x\n", r32(gcc, 0x49004), r32(gcc, 0x49018));
    if (!clocksOn()) return false;
    printf("UsbLog: clocks on, phy COMMON0 0x%08x CTRL2 0x%08x\n", r32(phy, 0x54), r32(phy, 0x64));

    IOBufferMemoryDescriptor *mem = IOBufferMemoryDescriptor::inTaskWithPhysicalMask(kernel_task,
        (IOOptionBits)kIODirectionInOut | (IOOptionBits)kIOMemoryPhysicallyContiguous | (IOOptionBits)kIOMapInhibitCache, kDmaBytes, 0x0000fffffffff000ULL);
    if (!mem || mem->prepare() != kIOReturnSuccess) { failure = "DMA buffer allocation failed"; return false; }
    dma = (uint8_t *)mem->getBytesNoCopy();
    dmaPa = mem->getPhysicalSegment(0, nullptr, kIOMemoryMapperNone);
    if (!dma || !dmaPa) { failure = "DMA buffer address"; return false; }
    memset(dma, 0, kDmaBytes);
    printf("UsbLog: DMA buffer pa 0x%llx\n", dmaPa);

    UfsSmmuPlan plan = planUfsSmmu(kStream, dmaPa, kDmaBytes, [smmu](unsigned o) { return r32(smmu, o); });
    const char *smmuError = configureUfsSmmu(plan, kStream, [smmu](unsigned o) { return r32(smmu, o); },
                                             [smmu](unsigned o, uint32_t v) { w32(smmu, o, v); });
    printf("UsbLog: SMMU stream 0x%x: %s (slot %u bank %u smr 0x%x s2cr 0x%x)\n", kStream, smmuError ? smmuError : "bypass",
           plan.slot, plan.bank, plan.smr, plan.s2cr);
    if (smmuError) { failure = smmuError; return false; }

    pulse(0x49000);   // GCC_USB30_PRIM_BCR: controller block reset
    if (doPhy) phyInit();
    // dwc3-qcom: UTMI clock as PIPE clock (no USB 3 PHY), then VBUS valid override for device mode.
    rmw(qs, 0x08, 0, 1u << 8); IODelay(200);
    rmw(qs, 0x08, 0, (1u << 0) | (1u << 3)); IODelay(200);
    rmw(qs, 0x08, 1u << 8, 0);
    rmw(qs, 0x30, 0, 1u << 24);
    rmw(qs, 0x10, 0, (1u << 20) | (1u << 28));

    const uint32_t id = r32(core, 0xc120);
    printf("UsbLog: GSNPSID 0x%08x\n", id);
    if ((id >> 16) != 0x5533 && (id >> 16) != 0x3331 && (id >> 16) != 0x3332) { failure = "no DWC3 at 0x0a600000"; return false; }

    w32(core, 0xc704, 1u << 30);   // DCTL.CSFTRST
    if (!waitBits(core, 0xc704, 1u << 30, 0, 100000)) { failure = "DWC3 soft reset timed out"; return false; }
    rmw(core, 0xc200, (1u << 6) | (1u << 8), 0);              // GUSB2PHYCFG: no SUSPHY, no ENBLSLPM (sm8450 quirks)
    rmw(core, 0xc110, 3u << 12, 2u << 12);                    // GCTL: device role
    rmw(core, 0xc700, 7u | (0x7fu << 3), 0);                  // DCFG: high speed, address 0
    w32(core, 0xc400, (uint32_t)(dmaPa + kEvt)); w32(core, 0xc404, (uint32_t)((dmaPa + kEvt) >> 32));
    w32(core, 0xc408, (1u << 31) | kEvtBytes);               // masked: polled
    w32(core, 0xc40c, r32(core, 0xc40c) & 0xfffc);
    evtPos = 0;
    w32(core, 0xc708, (1u << 0) | (1u << 1) | (1u << 2));    // DEVTEN: disconnect, reset, connect done
    if (!depcmd(0, 0x9, 0, 0, 0) || !epConfig(0, 0, 64, 0, false) || !epConfig(1, 0, 64, 0, false)) {
        failure = "ep0 configuration failed"; return false;
    }
    w32(core, 0xc720, 3u);                                    // DALEPENA: ep0 out and in
    armSetup();
    rmw(core, 0xc704, 0, 1u << 31);                           // DCTL.RUN_STOP
    if (!waitBits(core, 0xc70c, 1u << 22, 0, 100000)) { failure = "controller still halted after RUN_STOP"; return false; }
    return true;
}
} // namespace ul
} // namespace

extern "C" volatile uint32_t native_negroni_usblog_state;
volatile uint32_t native_negroni_usblog_state;

static void usbLogStart(void)
{
    unsigned on = 0, doPhy = 1;   // off by default: bring-up hung the phone (usblog2)
    PE_parse_boot_argn("negroni-usblog", &on, sizeof(on));
    PE_parse_boot_argn("negroni-usblog-phy", &doPhy, sizeof(doPhy));
    if (!on || ul::state) return;
    if (!ul::bringUp(doPhy != 0)) {
        ul::state = 2; native_negroni_usblog_state = 2;
        printf("UsbLog: FAILED: %s\n", ul::failure ? ul::failure : "?");
        return;
    }
    ul::state = 1; native_negroni_usblog_state = 1;
    printf("UsbLog: running; connect USB to the Mac (high speed CDC-ACM 1209:0001)\n");
    thread_t thread = nullptr;
    if (kernel_thread_start(ul::worker, nullptr, &thread) == KERN_SUCCESS) thread_deallocate(thread);
}
