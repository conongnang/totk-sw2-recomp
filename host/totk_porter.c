/* nn::ro and the Porter module (Zelda Notes, the Nintendo Switch App link of TotK's Switch 2 Edition), with no module
   loaded.

   TotK's Porter manager (main 6fc84352) waits for `.nrr/AllDll.Nin_Ounce_NVN2.nrr`, registers it with
   nn::ro::RegisterModuleInfo, asks nn::ro::GetBufferSize for `.nro/libPorterDll.Nin_Ounce_NVN2.nro`, allocates that
   much from its Porter heap and calls nn::ro::LoadModule; it aborts if any of them fails. Then it calls the module
   through main's 29 imports of `porter::global::*` (Environment, Messaging, Ugcstore), which no ExeFS module defines.
   The host loads no code: every one of those calls is answered here, as an offline console with no Nintendo Account
   linked would leave them: not authenticated, no messages, no store. The game then runs with Zelda Notes off.

   Main also reads the objects the two instance() calls return directly: Environment's +0x90 and +0xb8, Messaging's
   +0xa0, +0xa8, +0xc0 (an int, -1 when there is no request: main 0x81dab160 skips the request then; 0 would make it
   write through a null pointer at 0x81dab1a0) and +0xc4..+0xd4, +0x130. So instance() returns a zeroed object of its
   own in guest memory, Messaging's +0xc0 set to -1, never NULL. */
#include "hos.h"
#include <string.h>
#include <windows.h>   /* (Interlocked*) */

/* ---- nn::ro: modules are not loaded ---------------------------------------------------------------------------- */
static void ro_note(const char *what) {
    static volatile long told;
    if (InterlockedIncrement(&told) <= 8) hos_log("ro: %s: no module is loaded (the calls into it are the host's)", what);
}
HLE(_ZN2nn2ro10InitializeEv) { RET(0); }
/* ProtectRelro(void const*, void const*, void const*, void const*, void const*): every module's DT_INIT calls it; the
   host keeps the image writable */
HLE(_ZN2nn2ro12ProtectRelroEPKvS2_S2_S2_S2_) { RET(0); }
/* RegisterModuleInfo(RegistrationInfo*, void const* nrr) */
HLE(_ZN2nn2ro18RegisterModuleInfoEPNS0_16RegistrationInfoEPKv) {
    ro_note("RegisterModuleInfo");
    RET(0);
}
HLE(_ZN2nn2ro20UnregisterModuleInfoEPNS0_16RegistrationInfoE) { RET(0); }
/* GetBufferSize(size_t* out, void const* nro): a page, which the game allocates and the host never touches */
HLE(_ZN2nn2ro13GetBufferSizeEPmPKv) {
    if (ARG(0)) G64(ARG(0)) = 0x1000;
    RET(0);
}
/* LoadModule(Module*, void const* nro, void* buffer, size_t, int flags): succeeds with nothing loaded. The game asks
   no symbol of it (no LookupModuleSymbol import): it reaches the module only through its imports, answered below. */
HLE(_ZN2nn2ro10LoadModuleEPNS0_6ModuleEPKvPvmi) {
    ro_note("LoadModule");
    RET(0);
}
HLE(_ZN2nn2ro12UnloadModuleEPNS0_6ModuleE) { RET(0); }

/* ---- porter::global: offline, not authenticated ------------------------------------------------------------------ */
static uint64_t porter_object(volatile uint64_t *slot, int messaging) {
    if (!*slot) {
        const uint64_t o = hos_sys_alloc(0x200, 0x40);   /* zeroed */
        if (messaging) G32(o + 0xc0) = 0xffffffffu;      /* (no request) */
        if (InterlockedCompareExchange64((volatile LONG64 *)slot, (LONG64)o, 0)) { /* (another thread's won: this one stays unused) */ }
    }
    return *slot;
}
static volatile uint64_t environment, messaging;
static void porter_note(const char *what) {
    static volatile long told;
    if (InterlockedIncrement(&told) <= 4) hos_log("porter: %s: Zelda Notes is off (no module; offline, not authenticated)", what);
}

HLE(_ZN6porter6global11Environment8instanceEv) { RET(porter_object(&environment, 0)); }
HLE(_ZN6porter6global9Messaging8instanceEv) { RET(porter_object(&messaging, 1)); }
/* createInstance(sead::Heap*), deleteInstance() */
HLE(_ZN6porter6global11Environment14createInstanceEPN4sead4HeapE) {
    porter_note("Environment::createInstance");
    RET(porter_object(&environment, 0));
}
HLE(_ZN6porter6global11Environment14deleteInstanceEv) {}
/* initialize(sead::Heap*, nn::account::UserHandle const&, int, sead::SafeString, Credentials const*, char const*) */
HLE(_ZN6porter6global11Environment10initializeEPN4sead4HeapERKN2nn7account10UserHandleEiNS2_14SafeStringBaseIcEEPKNS0_11CredentialsEPKc) {
    RET(0);
}
HLE(_ZN6porter6global11Environment7connectEv) { RET(0); }
HLE(_ZN6porter6global11Environment19initializeMessagingEv) { RET(0); }
HLE(_ZN6porter6global11Environment17finalizeMessagingEv) { RET(0); }
HLE(_ZN6porter6global11Environment23updateVoiceMemoryConfigEv) { RET(0); }
/* isAuthenticated() -> bool (the game reads the low byte): never */
HLE(_ZN6porter6global11Environment15isAuthenticatedEv) { RET(0); }
/* isVirtualAmiiboTarget(int) const -> bool */
HLE(_ZNK6porter6global11Environment21isVirtualAmiiboTargetEi) { RET(0); }
/* getCredentials(Credentials*) const: none (zero) */
HLE(_ZNK6porter6global11Environment14getCredentialsEPNS0_11CredentialsE) { RET(0); }
/* getNplnUserIdForDebug(sead::BufferedSafeString*) const: left as it is */
HLE(_ZNK6porter6global11Environment21getNplnUserIdForDebugEPN4sead22BufferedSafeStringBaseIcEE) { RET(0); }
/* ForEachVoiceMemory(sead::IDelegate2<int, VoiceMemorySpotInfo const&>*) const: there are none, the delegate is not called */
HLE(_ZNK6porter6global11Environment18ForEachVoiceMemoryEPN4sead10IDelegate2IiRKNS0_19VoiceMemorySpotInfoEEE) { RET(0); }
/* GetVoiceMemoryInfo(VoiceMemorySpotInfo*, int) const -> bool: none */
HLE(_ZNK6porter6global11Environment18GetVoiceMemoryInfoEPNS0_19VoiceMemorySpotInfoEi) { RET(0); }

HLE(_ZN6porter6global9Messaging13invokeRequestEv) { RET(0); }
HLE(_ZN6porter6global9Messaging23invokeReceivedMessages_Ev) { RET(0); }
HLE(_ZN6porter6global9Messaging17sendMemoryMessageERKNS0_18MessagingMemoryArgE) { RET(0); }
HLE(_ZN6porter6global9Messaging20sendConciergeMessageERKNS0_21MessagingConciergeArgE) { RET(0); }
HLE(_ZN6porter6global9Messaging24sendSaveDataFlagsMessageEPN4sead10IDelegate1IPNS3_IRKNS0_39MessagingUpdateSaveDataFlagsCallbackArgEEEEE) {
    RET(0);
}

/* The item box, photos, amiibo and daily challenge of the app's store: each fails (0 / false), its outputs left zero */
HLE(_ZN6porter6global8Ugcstore9GetStatusEPNS0_14UgcstoreStatusERKN4sead14SafeStringBaseIcEEPKcm) { RET(0); }
HLE(_ZN6porter6global8Ugcstore10GetCombineEPN4sead11IDelegate1RIRKNS0_19UgcstoreCombineDataEbEE) { RET(0); }
HLE(_ZN6porter6global8Ugcstore13CreateCombineERKNS0_19UgcstoreCombineDataE) { RET(0); }
HLE(_ZN6porter6global8Ugcstore11CreatePhotoERKN4sead6BufferINS0_17UgcstorePhotoDataEEERKN2nn4time9PosixTimeEiPb) {
    if (ARG(3)) *(uint8_t *)GP(ARG(3)) = 0;
    RET(0);
}
HLE(_ZN6porter6global8Ugcstore13ConsumeAmiiboEPbi) {
    if (ARG(0)) *(uint8_t *)GP(ARG(0)) = 0;
    RET(0);
}
HLE(_ZN6porter6global8Ugcstore15InsertToItemBoxERKNS0_26UgcstoreInsertToItemBoxArgE) { RET(0); }
HLE(_ZN6porter6global8Ugcstore19WithdrawFromItemBoxERKNS0_30UgcstoreWithdrawFromItemBoxArgE) { RET(0); }
HLE(_ZN6porter6global8Ugcstore20UpdateAmiiboUsedDataEPN4sead6BufferINS0_22UgcstoreAmiiboUsedDataEEEPiS7_) {
    if (ARG(1)) G32(ARG(1)) = 0;
    if (ARG(2)) G32(ARG(2)) = 0;
    RET(0);
}
HLE(_ZN6porter6global8Ugcstore27SetDailyChallengeEffectUsedEN2nn4time9PosixTimeE) { RET(0); }
