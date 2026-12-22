/* applet_host — lightweight SystemApplet NRO host for Switch 2 LibraryApplets.
 *
 * Spawned by nx2_loader in place of System (0400000000001000) when the "LCA1"
 * harness spec header is active in exefs_pack.bin. Connects to real native am
 * via appletAE (OpenSystemAppletProxy) and launches the target LibraryApplet
 * natively using ILibraryAppletCreator::CreateLibraryApplet + Start.
 */
#include <switch.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

u32 __nx_applet_type = AppletType_SystemApplet;
size_t __nx_heap_size = 0x4000000; /* 64 MiB heap */

void __appInit(void) {}
void __appExit(void) {}

#define HARNESS_APPLET_MAGIC 0x3141434CU /* "LCA1" */

typedef struct {
    u32 magic;
    u32 applet_id;
    u32 la_version;
    u32 la_mode;
    u32 action; /* 0 = LibraryApplet launch, 1 = Overlay wait/trigger */
    u32 arg_size;
    u8  arg_data[0x400];
} HarnessAppletSpec;

_Static_assert(sizeof(HarnessAppletSpec) == 24 + 0x400, "HarnessAppletSpec size");

static void dbg(const char *fmt, ...) {
    char buf[512];
    va_list va;
    va_start(va, fmt);
    int n = vsnprintf(buf, sizeof(buf), fmt, va);
    va_end(va);
    if (n > 0) {
        size_t len = (size_t)n;
        if (len >= sizeof(buf)) len = sizeof(buf) - 1;
        svcOutputDebugString(buf, len);
    }
}

static Result fetch_harness_spec(HarnessAppletSpec *out) {
    memset(out, 0, sizeof(*out));
    Service ldr = {0};
    Result rc = smGetService(&ldr, "nx2:ldr");
    if (R_FAILED(rc)) {
        dbg("[applet_host] smGetService(nx2:ldr) rc=0x%x\n", rc);
        return rc;
    }
    rc = serviceDispatch(&ldr, 2,
        .buffer_attrs = { SfBufferAttr_HipcMapAlias | SfBufferAttr_Out },
        .buffers = { { out, sizeof(*out) } },
    );
    serviceClose(&ldr);
    return rc;
}

static Result dump_last_applet_threads(void) {
    Service ldr = {0};
    Result rc = smGetService(&ldr, "nx2:ldr");
    if (R_FAILED(rc)) return rc;
    rc = serviceDispatch(&ldr, 3);
    serviceClose(&ldr);
    return rc;
}

static Service g_adraw_srv;
static Service g_adraw_res_sess;
static TransferMemory g_adraw_res_tmem;
static Handle g_adraw_res_ev = INVALID_HANDLE;

static void init_adraw_resource_session(void) {
    Result rc_open = MAKERESULT(1, 1);
    for (int tries = 0; tries < 50; tries++) {
        rc_open = smGetService(&g_adraw_srv, "adraw:a");
        if (R_SUCCEEDED(rc_open)) break;
        svcSleepThread(50000000ULL);
    }

    u64 aruid = appletGetAppletResourceUserId();
    if (aruid == 0ULL) aruid = 1ULL;

    Result rc_res = MAKERESULT(1, 1);
    if (R_SUCCEEDED(rc_open)) {
        rc_res = serviceDispatchIn(&g_adraw_srv, 1, aruid,
            .in_send_pid = true,
            .out_num_objects = 1,
            .out_objects = &g_adraw_res_sess,
        );
    }

    u64 my_pid = 0ULL;
    u64 out_pid = 0ULL;
    Result rc_pid = MAKERESULT(1, 1);
    if (R_SUCCEEDED(rc_res)) {
        svcGetProcessId(&my_pid, CUR_PROCESS_HANDLE);
        rc_pid = serviceDispatchInOut(&g_adraw_res_sess, 1, my_pid, out_pid);
    }

    Result rc_tmem = MAKERESULT(1, 1);
    Result rc_reg = MAKERESULT(1, 1);
    if (R_SUCCEEDED(rc_pid)) {
        rc_tmem = tmemCreate(&g_adraw_res_tmem, 0x100000ULL, Perm_None);
        if (R_SUCCEEDED(rc_tmem)) {
            struct {
                u32 count;
                u32 pad;
                u64 size;
            } reg_in = { 15U, 0U, 0x100000ULL };
            rc_reg = serviceDispatchIn(&g_adraw_res_sess, 10, reg_in,
                .in_num_handles = 1,
                .in_handles = { g_adraw_res_tmem.handle },
                .out_handle_attrs = { SfOutHandleAttr_HipcCopy },
                .out_handles = &g_adraw_res_ev,
            );
        }
    }

    dbg("[applet_host] adraw:a open=0x%x aruid=0x%llx res=0x%x pid_chk=0x%x(0x%llx==0x%llx) tmem=0x%x reg=0x%x ev=0x%x\n",
        rc_open, (unsigned long long)aruid, rc_res, rc_pid,
        (unsigned long long)my_pid, (unsigned long long)out_pid,
        rc_tmem, rc_reg, g_adraw_res_ev);
}

static Result drain_messages(const char *tag) {
    Service *csg = appletGetServiceSession_CommonStateGetter();
    if (!csg || !serviceIsActive(csg)) return 0;
    serviceAssumeDomain(csg);
    for (int i = 0; i < 8; i++) {
        u32 msg = 0;
        Result rc = serviceDispatchOut(csg, 1, msg);
        if (R_FAILED(rc)) return rc;
        dbg("[applet_host] %s msg=0x%x\n", tag, msg);
        if (msg == AppletMessage_RequestToDisplay) {
            Result rca = appletApproveToDisplay();
            dbg("[applet_host] ApproveToDisplay rc=0x%x\n", rca);
        }
    }
    return 0;
}

static void ensure_real_account_uid(AccountUid *out_uid) {
    memset(out_uid, 0, sizeof(*out_uid));
    out_uid->uid[0] = 1ULL;
    Result rc_acc = accountInitialize(AccountServiceType_Administrator);
    if (R_FAILED(rc_acc)) {
        dbg("[applet_host] accountInitialize(Admin) rc=0x%x\n", rc_acc);
        return;
    }
    AccountUid uids[8];
    s32 cnt = 0;
    Result rc_list = accountListAllUsers(uids, 8, &cnt);
    dbg("[applet_host] acc:su list rc=0x%x cnt=%d\n", rc_list, cnt);
    if (R_SUCCEEDED(rc_list) && cnt > 0 && accountUidIsValid(&uids[0])) {
        *out_uid = uids[0];
    } else {
        Service *acc = accountGetServiceSession();
        AccountUid new_uid = {0};
        Result rc_beg = serviceDispatchOut(acc, 200, new_uid);
        Result rc_cmp = MAKERESULT(1, 1);
        if (R_SUCCEEDED(rc_beg) && accountUidIsValid(&new_uid)) {
            rc_cmp = serviceDispatchIn(acc, 201, new_uid);
            if (R_SUCCEEDED(rc_cmp)) {
                *out_uid = new_uid;
            }
        }
        dbg("[applet_host] acc:su register beg=0x%x(0x%llx) cmp=0x%x\n",
            rc_beg, (unsigned long long)new_uid.uid[0], rc_cmp);
    }
    accountExit();
}

int main(int argc, char *argv[]) {
    (void)argc;
    (void)argv;

    dbg("[applet_host] start core=%u\n", svcGetCurrentProcessorNumber());
    hosversionSet(MAKEHOSVERSION(23, 0, 1));

    Result rc = smInitialize();
    dbg("[applet_host] smInitialize=0x%x\n", rc);
    if (R_FAILED(rc)) return 1;

    HarnessAppletSpec spec;
    Result rc_spec = fetch_harness_spec(&spec);
    dbg("[applet_host] spec rc=0x%x magic=0x%x applet_id=0x%x ver=0x%x mode=%u action=%u arg_sz=%u\n",
        rc_spec, spec.magic, spec.applet_id, spec.la_version, spec.la_mode, spec.action, spec.arg_size);
    if (R_FAILED(rc_spec) || spec.magic != HARNESS_APPLET_MAGIC) {
        dbg("[applet_host] missing or invalid LCA1 spec\n");
        for (;;) svcSleepThread(60000000000ULL);
    }

    Result rc_ss = setsysInitialize();
    dbg("[applet_host] setsysInitialize=0x%x\n", rc_ss);
    if (R_SUCCEEDED(rc_ss)) {
        /* Switch 2 Overlay (OverlayAppletRoot) gates all UI panels (including SwkbdModeless)
         * on IsCompletedStarter: set:sys cmd 265 (GetInitialLaunchSettings v2, 0x30 bytes) bit 0.
         * Mark InitialLaunchCompleted if unset so Overlay enters ready state immediately. */
        struct {
            u32 flags;
            u8 rest[44];
        } init_cfg;
        _Static_assert(sizeof(init_cfg) == 0x30U, "InitialLaunchSettings v2 size mismatch");
        memset(&init_cfg, 0, sizeof(init_cfg));
        Service *ss = setsysGetServiceSession();
        Result rc_g = serviceDispatchOut(ss, 265, init_cfg);
        dbg("[applet_host] setsys GetInitialLaunchV2(265) rc=0x%x flags=0x%x\n", rc_g, init_cfg.flags);
        if (R_SUCCEEDED(rc_g) && (init_cfg.flags & 1U) == 0U) {
            init_cfg.flags |= 1U;
            Result rc_s = serviceDispatchIn(ss, 266, init_cfg);
            dbg("[applet_host] setsys SetInitialLaunchV2(266) flags=0x%x rc=0x%x\n", init_cfg.flags, rc_s);
        }
    }

    /* Wait until native am finishes registering appletAE. */
    Result rc_ap = MAKERESULT(1, 1);
    for (int tries = 0; tries < 100; tries++) {
        rc_ap = appletInitialize();
        if (R_SUCCEEDED(rc_ap)) break;
        svcSleepThread(100000000ULL); /* 100 ms */
    }
    dbg("[applet_host] appletInitialize=0x%x\n", rc_ap);
    if (R_FAILED(rc_ap)) {
        for (;;) svcSleepThread(60000000000ULL);
    }

    Service *wnd = appletGetServiceSession_WindowController();
    Result rc_fg_r = MAKERESULT(1, 1);
    if (wnd && serviceIsActive(wnd)) {
        serviceAssumeDomain(wnd);
        rc_fg_r = serviceDispatch(wnd, 10); /* AcquireForegroundRights */
    }
    Result rc_hrd = appletSetHandlesRequestToDisplay(false);
    Result rc_app = appletApproveToDisplay();
    Result rc_vis = appletSetAppletWindowVisibility(false);
    Result rc_fhm = appletSetFocusHandlingMode(AppletFocusHandlingMode_NoSuspend);
    bool nr_out = false;
    appletNotifyRunning(&nr_out);
    Result rc_lk = appletLockExit();
    Result rc_fg = appletRequestToGetForeground();
    dbg("[applet_host] rights=0x%x hrd=0x%x app=0x%x vis=0x%x fhm=0x%x nr=%d lock=0x%x req_fg=0x%x focus=%d\n",
        rc_fg_r, rc_hrd, rc_app, rc_vis, rc_fhm, nr_out ? 1 : 0, rc_lk, rc_fg, (int)appletGetFocusState());
    init_adraw_resource_session();
    drain_messages("boot");

    if (spec.action == 1U) {
        dbg("[applet_host] overlay mode: waiting for overlay init then triggering\n");
        for (int i = 0; i < 50; i++) {
            drain_messages("ovl_wait");
            svcSleepThread(500000000ULL);
        }
        Result rc_hb = appletPerformSystemButtonPressing(AppletSystemButtonType_HomeButtonLongPressing);
        dbg("[applet_host] PerformSystemButton(HomeLong)=0x%x\n", rc_hb);
        for (int i = 0; i < 10; i++) {
            drain_messages("ovl_post_hb");
            svcSleepThread(500000000ULL);
        }
        Result rc_pb = appletPerformSystemButtonPressing(AppletSystemButtonType_PowerButtonLongPressing);
        dbg("[applet_host] PerformSystemButton(PowerLong)=0x%x\n", rc_pb);
        for (u32 iter = 0;; iter++) {
            drain_messages("ovl");
            if (iter > 0U && (iter % 30U) == 0U) {
                Result rc_retry = appletPerformSystemButtonPressing(AppletSystemButtonType_HomeButtonLongPressing);
                dbg("[applet_host] retry HomeLong=0x%x\n", rc_retry);
            }
            if (iter > 0U && (iter % 90U) == 0U) {
                dump_last_applet_threads();
            }
            svcSleepThread(500000000ULL);
        }
    }

    if (spec.action == 2U) {
        SwkbdInline kbd;
        Result rc_c = swkbdInlineCreate(&kbd);
        Result rc_l = R_SUCCEEDED(rc_c) ? swkbdInlineLaunchForLibraryApplet(&kbd, SwkbdInlineMode_AppletDisplay, 0) : rc_c;
        dbg("[applet_host] swkbdInline create=0x%x launch=0x%x\n", rc_c, rc_l);
        if (R_FAILED(rc_l)) {
            for (;;) {
                drain_messages("swkbd_fail");
                svcSleepThread(500000000ULL);
            }
        }
        svcSleepThread(2000000000ULL);
        SwkbdAppearArg appear;
        swkbdInlineMakeAppearArg(&appear, SwkbdType_Normal);
        swkbdInlineAppearArgSetOkButtonText(&appear, "OK");
        swkbdInlineAppear(&kbd, &appear);
        SwkbdState prev_st = (SwkbdState)-1;
        bool reappeared = false;
        for (u32 iter = 0;; iter++) {
            SwkbdState st = SwkbdState_Inactive;
            Result rc_u = swkbdInlineUpdate(&kbd, &st);
            if (st != prev_st || (iter % 50U) == 0U) {
                dbg("[applet_host] swkbdInlineUpdate iter=%u rc=0x%x state=%d\n", iter, rc_u, (int)st);
                prev_st = st;
            }
            if (!reappeared && st == SwkbdState_Initialized) {
                reappeared = true;
                swkbdInlineAppear(&kbd, &appear);
                dbg("[applet_host] swkbdInline re-sent Appear on Initialized\n");
            }
            drain_messages("swkbd");
            svcSleepThread(200000000ULL);
        }
    }

    if (spec.applet_id == 0x11U) {
        dbg("[applet_host] waiting for Overlay UI2D init before launching TextEditor\n");
        for (int i = 0; i < 1500; i++) {
            drain_messages("swkbd_wait_ovl");
            svcSleepThread(500000000ULL);
        }
        dbg("[applet_host] Overlay wait done, launching TextEditor\n");
    }

    AppletHolder holder;
    memset(&holder, 0, sizeof(holder));
    Result rc_cr = appletCreateLibraryApplet(&holder, (AppletId)spec.applet_id, (LibAppletMode)spec.la_mode);
    dbg("[applet_host] CreateLibraryApplet(0x%x, mode=%u) rc=0x%x\n",
        spec.applet_id, spec.la_mode, rc_cr);
    if (R_FAILED(rc_cr)) {
        drain_messages("post_create_fail");
        for (;;) svcSleepThread(60000000000ULL);
    }

    bool skip_common_args = false;
    u32 la_ver = spec.la_version;
    bool play_startup_sound = false;

    /* Native LibApplet CommonArguments version overrides (matching libounce). */
    if (spec.arg_size == 0U) {
        switch (spec.applet_id) {
            case 0x0a: la_ver = 0x2U; break;                   /* LibraryAppletAuth (Pin) */
            case 0x0c: la_ver = 0x8U; play_startup_sound = true; break; /* Controller */
            case 0x0e: la_ver = 0x0U; break;                   /* Error/Viewer */
            case 0x10: la_ver = 0x20000U; break;               /* PlayerSelect (Account) */
            case 0x11: la_ver = 0x8000DU; break;               /* Swkbd (TextEditor) */
            case 0x12: skip_common_args = true; break;         /* MiiEdit skips CommonArguments */
            case 0x15: la_ver = 0x10000U; play_startup_sound = true; break; /* PhotoViewer */
            case 0x1a: la_ver = 0x10000U; play_startup_sound = true; break; /* MyPage */
            case 0x01000013:
            case 0x01000017:
            case 0x01000018:
            case 0x01000032:
                la_ver = 0x80000U;
                break;
            case 0x01000023:
                la_ver = 0x0U;
                break;
            default: break;
        }
    }

    Result rc_ca = 0;
    if (!skip_common_args) {
        LibAppletArgs cargs;
        libappletArgsCreate(&cargs, la_ver);
        if (play_startup_sound) libappletArgsSetPlayStartupSound(&cargs, true);
        rc_ca = libappletArgsPush(&cargs, &holder);
        dbg("[applet_host] libappletArgsPush(ver=0x%x) rc=0x%x\n", la_ver, rc_ca);
    } else {
        dbg("[applet_host] skipping CommonArguments for applet 0x%x\n", spec.applet_id);
    }

    SwkbdConfig swkbd_cfg;
    bool swkbd_cfg_init = false;
    AppletStorage swkbd_tmem_st = {0};
    bool swkbd_tmem_init = false;

    if (R_SUCCEEDED(rc_ca) && spec.arg_size > 0U && spec.arg_size <= sizeof(spec.arg_data)) {
        Result rc_arg = libappletPushInData(&holder, spec.arg_data, spec.arg_size);
        dbg("[applet_host] PushInData(spec sz=%u) rc=0x%x\n", spec.arg_size, rc_arg);
    } else if (R_SUCCEEDED(rc_ca)) {
        switch (spec.applet_id) {
            case 0x0a: { /* PctlAuthArg (RegisterPasscode) */
                PctlAuthArg pa;
                memset(&pa, 0, sizeof(pa));
                pa.type = PctlAuthType_RegisterPasscode;
                Result r1 = libappletPushInData(&holder, &pa, sizeof(pa));
                dbg("[applet_host] PushInData(PctlAuthArg) rc=0x%x\n", r1);
                break;
            }
            case 0x0c: { /* Controller: HidLaControllerSupportArgPrivate + HidLaControllerSupportArg */
                HidLaControllerSupportArgPrivate priv;
                HidLaControllerSupportArg carg;
                memset(&priv, 0, sizeof(priv));
                hidLaCreateControllerSupportArg(&carg);
                priv.private_size = sizeof(priv);
                priv.arg_size = sizeof(carg);
                priv.flag0 = 1;
                priv.flag1 = 1;
                priv.mode = HidLaControllerSupportMode_ShowControllerSupport;
                priv.controller_support_caller = HidLaControllerSupportCaller_Application;
                priv.npad_style_set = 0x1fU;
                priv.npad_joy_hold_type = 0U;
                Result r1 = libappletPushInData(&holder, &priv, sizeof(priv));
                Result r2 = libappletPushInData(&holder, &carg, sizeof(carg));
                dbg("[applet_host] PushInData(Controller priv+arg) rc1=0x%x rc2=0x%x\n", r1, r2);
                break;
            }
            case 0x0e: { /* ErrorCommonArg */
                ErrorCommonArg ea;
                memset(&ea, 0, sizeof(ea));
                ea.hdr.type = ErrorType_Normal;
                ea.res = MAKERESULT(1, 1);
                Result r1 = libappletPushInData(&holder, &ea, sizeof(ea));
                dbg("[applet_host] PushInData(ErrorCommonArg) rc=0x%x\n", r1);
                break;
            }
            case 0x10: { /* PselUiSettings (UserSelector) */
                PselUiSettings ps;
                pselUiCreate(&ps, PselUiMode_UserSelector);
                ps.settings.is_permitted = 1;
                ps.settings.unk_x92 = 1;
                ps.settings.unk_x96 = 1;
                ps.settings.unk_x97 = 1;
                Result r1 = libappletPushInData(&holder, &ps, sizeof(ps));
                dbg("[applet_host] PushInData(PselUiSettings) rc=0x%x\n", r1);
                break;
            }
            case 0x11: { /* SwkbdArgVB + TransferMemory workbuf */
                Result r0 = swkbdCreate(&swkbd_cfg, 0);
                if (R_SUCCEEDED(r0)) {
                    swkbd_cfg_init = true;
                    swkbdConfigMakePresetDefault(&swkbd_cfg);
                    swkbdConfigSetHeaderText(&swkbd_cfg, "Nintendo Switch 2");
                    swkbdConfigSetSubText(&swkbd_cfg, "TextEditor Test");
                    swkbdConfigSetGuideText(&swkbd_cfg, "Saisissez du texte");
                    swkbdConfigSetInitialText(&swkbd_cfg, "Bonjour NX2");
                    swkbdConfigSetOkButtonText(&swkbd_cfg, "OK");
                    SwkbdArgVB avb;
                    memset(&avb, 0, sizeof(avb));
                    memcpy(&avb.arg, &swkbd_cfg.arg.arg.arg, sizeof(avb.arg));
                    memcpy(avb.textGrouping, swkbd_cfg.arg.textGrouping, sizeof(avb.textGrouping));
                    Result r1 = libappletPushInData(&holder, &avb, sizeof(avb));
                    Result r2 = appletCreateTransferMemoryStorage(&swkbd_tmem_st, swkbd_cfg.workbuf, swkbd_cfg.workbuf_size, true);
                    Result r3 = R_SUCCEEDED(r2) ? appletHolderPushInData(&holder, &swkbd_tmem_st) : r2;
                    if (R_SUCCEEDED(r2)) swkbd_tmem_init = true;
                    dbg("[applet_host] PushInData(Swkbd) rc0=0x%x rc1=0x%x rc2=0x%x rc3=0x%x\n", r0, r1, r2, r3);
                } else {
                    dbg("[applet_host] swkbdCreate rc=0x%x\n", r0);
                }
                break;
            }
            case 0x12: { /* MiiLaAppletInput */
                MiiLaAppletInput mi;
                memset(&mi, 0, sizeof(mi));
                mi.version = 4;
                mi.mode = MiiLaAppletMode_ShowMiiEdit;
                Result r1 = libappletPushInData(&holder, &mi, sizeof(mi));
                dbg("[applet_host] PushInData(MiiLaAppletInput) rc=0x%x\n", r1);
                break;
            }
            case 0x15: { /* AlbumLaArg */
                u8 aa = AlbumLaArg_ShowAllAlbumFilesForHomeMenu;
                Result r1 = libappletPushInData(&holder, &aa, sizeof(aa));
                dbg("[applet_host] PushInData(AlbumLaArg) rc=0x%x\n", r1);
                break;
            }
            case 0x1a: { /* FriendsLaArg (ShowFriendList) */
                FriendsLaArg fa;
                memset(&fa, 0, sizeof(fa));
                fa.hdr.type = FriendsLaArgType_ShowFriendList;
                ensure_real_account_uid(&fa.hdr.uid);
                Result r1 = libappletPushInData(&holder, &fa, sizeof(fa));
                dbg("[applet_host] PushInData(FriendsLaArg uid=0x%llx) rc=0x%x\n",
                    (unsigned long long)fa.hdr.uid.uid[0], r1);
                break;
            }
            case 0x01000023: { /* News launch argument (48 bytes matching qlaunch +0x967a0) */
                struct {
                    AccountUid uid;
                    u8 pad[24];
                    u8 mode;
                    u8 pad2[7];
                } news_arg;
                _Static_assert(sizeof(news_arg) == 0x30, "NewsArg size");
                memset(&news_arg, 0, sizeof(news_arg));
                ensure_real_account_uid(&news_arg.uid);
                news_arg.mode = 2U;
                Result r1 = libappletPushInData(&holder, &news_arg, sizeof(news_arg));
                dbg("[applet_host] PushInData(NewsArg uid=0x%llx) rc=0x%x\n",
                    (unsigned long long)news_arg.uid.uid[0], r1);
                break;
            }
            case 0x01000013:
            case 0x01000018: { /* WebPage */
                WebCommonConfig wc;
                Result r0 = webPageCreate(&wc, "https://www.nintendo.com/");
                Result r1 = R_SUCCEEDED(r0) ? libappletPushInData(&holder, &wc.arg, sizeof(wc.arg)) : r0;
                dbg("[applet_host] PushInData(WebPage) rc0=0x%x rc1=0x%x\n", r0, r1);
                break;
            }
            case 0x01000017:
            case 0x01000032: { /* Offline Web */
                WebCommonConfig wc;
                Result r0 = webOfflineCreate(&wc, WebDocumentKind_SystemDataPage, 0x040000000000100fULL, "index.html");
                Result r1 = R_SUCCEEDED(r0) ? libappletPushInData(&holder, &wc.arg, sizeof(wc.arg)) : r0;
                dbg("[applet_host] PushInData(WebOffline) rc0=0x%x rc1=0x%x\n", r0, r1);
                break;
            }
            default:
                break;
        }
    }

    (void)swkbd_cfg_init;
    (void)swkbd_tmem_init;

    Result rc_st = appletHolderStart(&holder);
    dbg("[applet_host] appletHolderStart rc=0x%x focus=%d\n", rc_st, (int)appletGetFocusState());

    bool logged_finish = false;
    for (u32 iter = 0;; iter++) {
        if (!logged_finish && appletHolderCheckFinished(&holder)) {
            logged_finish = true;
            LibAppletExitReason reason = appletHolderGetExitReason(&holder);
            dbg("[applet_host] holder FINISHED reason=%d\n", (int)reason);
        }
        if (iter >= 600U && (iter % 600U) == 0U && !logged_finish) {
            Result rcd = dump_last_applet_threads();
            dbg("[applet_host] DumpLastDynThreads(iter=%u) rc=0x%x focus=%d\n",
                iter, rcd, (int)appletGetFocusState());
        }
        drain_messages("loop");
        svcSleepThread(500000000ULL);
    }
    return 0;
}
