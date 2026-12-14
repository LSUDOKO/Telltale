/* signald: the vehicle signal server, a QNX resource manager at /dev/vehicle.
 *
 *   echo "speed=88 brake=1" > /dev/vehicle     set signals (text, name=value)
 *   cat /dev/vehicle                           every signal and its age
 *
 * Programs that draw (telltaled, clusterd) take a snapshot with
 * DCMD_TT_SNAPSHOT and register a pulse with DCMD_TT_SUBSCRIBE; signald sends
 * that pulse (MsgDeliverEvent) whenever a value changes. A write with an
 * unknown name or an out-of-range value fails with EINVAL and changes
 * nothing after the bad token.
 *
 *   signald [-p prio]        default priority 55 */
#include <errno.h>
#include <fcntl.h>
#include <stdlib.h>
#include <unistd.h>
#include <sys/iofunc.h>
#include <sys/dispatch.h>
#include <sys/resmgr.h>
#include "tt_qnx.h"

#define MAX_SUBS 16

static struct tt_snapshot snap;
static struct { int used; int rcvid; void *ocb; struct sigevent ev; } subs[MAX_SUBS];
static resmgr_connect_funcs_t cfuncs;
static resmgr_io_funcs_t ifuncs;
static iofunc_attr_t attr;

static void notify(void)
{
    for (int i = 0; i < MAX_SUBS; i++)
        if (subs[i].used && MsgDeliverEvent(subs[i].rcvid, &subs[i].ev) == -1) {
            TT_LOG("signald: subscriber %d gone (%s), dropped", subs[i].rcvid, strerror(errno));
            subs[i].used = 0;
        }
}

static int io_write(resmgr_context_t *ctp, io_write_t *msg, RESMGR_OCB_T *ocb)
{
    int st = iofunc_write_verify(ctp, msg, ocb, NULL);
    if (st != EOK) return st;
    if ((msg->i.xtype & _IO_XTYPE_MASK) != _IO_XTYPE_NONE) return ENOSYS;
    size_t n = _IO_WRITE_GET_NBYTES(msg);
    char buf[4096];
    if (n >= sizeof buf) return EMSGSIZE;
    if (resmgr_msgread(ctp, buf, n, sizeof msg->i) != (ssize_t)n) return EFAULT;
    buf[n] = 0;
    uint64_t now = tt_now_ns();
    int changed;
    char err[128];
    int r = tt_apply(&snap.v, buf, n, now, &changed, err, sizeof err);
    if (changed) {
        snap.last_change_ns = now;
        notify();
    }
    if (r < 0) {
        snap.rejects++;
        TT_LOG("signald: rejected write: %s", err);
        return EINVAL;
    }
    snap.writes++;
    _IO_SET_WRITE_NBYTES(ctp, n);
    return EOK;
}

static int io_read(resmgr_context_t *ctp, io_read_t *msg, RESMGR_OCB_T *ocb)
{
    int st = iofunc_read_verify(ctp, msg, ocb, NULL);
    if (st != EOK) return st;
    if ((msg->i.xtype & _IO_XTYPE_MASK) != _IO_XTYPE_NONE) return ENOSYS;
    char out[2048];
    size_t len = tt_format(&snap.v, tt_now_ns(), out, sizeof out);
    int w = snprintf(out + len, sizeof out - len, "writes=%u rejects=%u subscribers=", snap.writes, snap.rejects);
    if (w > 0) len += (size_t)w;
    int ns = 0;
    for (int i = 0; i < MAX_SUBS; i++) ns += subs[i].used;
    w = snprintf(out + len, sizeof out - len, "%d\n", ns);
    if (w > 0) len += (size_t)w;
    off_t off = ocb->offset;
    if (off >= (off_t)len) { _IO_SET_READ_NBYTES(ctp, 0); return EOK; }
    size_t n = len - (size_t)off;
    if (n > _IO_READ_GET_NBYTES(msg)) n = _IO_READ_GET_NBYTES(msg);
    ocb->offset += n;
    _IO_SET_READ_NBYTES(ctp, n);
    SETIOV(ctp->iov, out + off, n);
    return _RESMGR_NPARTS(1);
}

static int io_devctl(resmgr_context_t *ctp, io_devctl_t *msg, RESMGR_OCB_T *ocb)
{
    int st = iofunc_devctl_default(ctp, msg, ocb);
    if (st != _RESMGR_DEFAULT) return st;
    void *data = _DEVCTL_DATA(msg->i);
    switch (msg->i.dcmd) {
    case DCMD_TT_SNAPSHOT:
        memcpy(data, &snap, sizeof snap);
        memset(&msg->o, 0, sizeof msg->o);
        msg->o.nbytes = sizeof snap;
        return _RESMGR_PTR(ctp, &msg->o, sizeof msg->o + sizeof snap);
    case DCMD_TT_SUBSCRIBE: {
        if (msg->i.nbytes < sizeof(struct sigevent)) return EINVAL;
        int slot = -1;
        for (int i = 0; i < MAX_SUBS; i++)
            if (subs[i].used && subs[i].ocb == ocb) slot = i;
        for (int i = 0; slot < 0 && i < MAX_SUBS; i++)
            if (!subs[i].used) slot = i;
        if (slot < 0) return EAGAIN;
        subs[slot].used = 1;
        subs[slot].rcvid = ctp->rcvid;
        subs[slot].ocb = ocb;
        memcpy(&subs[slot].ev, data, sizeof(struct sigevent));
        memset(&msg->o, 0, sizeof msg->o);
        return _RESMGR_PTR(ctp, &msg->o, sizeof msg->o);
    }
    }
    return ENOSYS;
}

static int io_close_ocb(resmgr_context_t *ctp, void *reserved, RESMGR_OCB_T *ocb)
{
    for (int i = 0; i < MAX_SUBS; i++)
        if (subs[i].used && subs[i].ocb == ocb) subs[i].used = 0;
    return iofunc_close_ocb_default(ctp, reserved, ocb);
}

int main(int argc, char **argv)
{
    int prio = 55, c;
    while ((c = getopt(argc, argv, "p:")) != -1)
        if (c == 'p') prio = atoi(optarg);
    dispatch_t *dpp = dispatch_create_channel(-1, DISPATCH_FLAG_NOLOCK);
    if (!dpp) { perror("dispatch_create"); return 1; }
    iofunc_func_init(_RESMGR_CONNECT_NFUNCS, &cfuncs, _RESMGR_IO_NFUNCS, &ifuncs);
    ifuncs.write = io_write;
    ifuncs.read = io_read;
    ifuncs.devctl = io_devctl;
    ifuncs.close_ocb = io_close_ocb;
    iofunc_attr_init(&attr, S_IFCHR | 0660, NULL, NULL);   /* root and the vehicle group only */
    attr.gid = TT_VEHICLE_GID;
    resmgr_attr_t rattr;
    memset(&rattr, 0, sizeof rattr);
    rattr.nparts_max = 1;
    rattr.msg_max_size = 4096 + 64;
    if (resmgr_attach(dpp, &rattr, TT_VEHICLE_PATH, _FTYPE_ANY, 0, &cfuncs, &ifuncs, &attr) == -1) {
        perror("resmgr_attach " TT_VEHICLE_PATH);
        return 1;
    }
    if (tt_set_prio(prio) != 0) TT_LOG("signald: could not set priority %d", prio);
    mlockall(MCL_CURRENT | MCL_FUTURE);
    dispatch_context_t *ctp = dispatch_context_alloc(dpp);
    TT_LOG("signald: serving %s at priority %d", TT_VEHICLE_PATH, prio);
    for (;;) {
        if (!(ctp = dispatch_block(ctp))) { perror("dispatch_block"); return 1; }
        dispatch_handler(ctp);
    }
}
