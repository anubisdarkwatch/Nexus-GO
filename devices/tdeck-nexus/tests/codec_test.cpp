#include <cassert>
#include <cstdio>
#include <cstring>
#include <set>
#include <string>

#include "../include/mesh_codec.h"
#include "../include/node_db.h"
#include "../include/radio_regions.h"
#include "../include/rf_tools.h"
#include "../include/sky_spy.h"

using namespace nexus::codec;

int main() {
  // 1. Verify Meshtastic LongFast channel hash matches Mesh-Nexus Python lora_wire.py
  assert(mtChannelHash("LongFast", MT_DEFAULT_PSK) == 0x08);

  // 2. Meshtastic TX encode -> decode roundtrip
  uint8_t mtBuf[256];
  const uint32_t src = 0x12345678u;
  const uint32_t pktId = 0x00A1B2C3u;
  size_t mtLen = mtEncodeText(mtBuf, sizeof(mtBuf), src, pktId, "Hello from T-Deck!");
  assert(mtLen > 16);

  MtDecoded mtOut;
  assert(mtDecodeFrame(mtBuf, mtLen, mtOut));
  assert(mtOut.isBroadcast);
  assert(mtOut.src == src);
  assert(mtOut.pktId == pktId);
  assert(mtOut.decrypted);
  assert(mtOut.portnum == 1);
  assert(std::string(mtOut.text) == "Hello from T-Deck!");

  // Wrong PSK should NOT decrypt
  uint8_t wrongKey[16] = {1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,16};
  MtDecoded mtWrong;
  assert(mtDecodeFrame(mtBuf, mtLen, mtWrong, wrongKey));
  assert(!mtWrong.decrypted);

  // 3. Verify MeshCore Public channel hash matches Python lora_wire.py (0x11)
  assert(mcChannelHash(MC_PUBLIC_PSK) == 0x11);

  // 4. MeshCore GRP_TXT encode -> decode roundtrip
  uint8_t mcBuf[256];
  size_t mcLen = mcEncodeGrpTxt(mcBuf, sizeof(mcBuf), "TDECK-7F", "Test MC over LoRa!", 1700000000u);
  assert(mcLen >= 21);
  assert(mcBuf[0] == 0x15); // GRP_TXT FLOOD
  assert(mcBuf[1] == 0x00); // 0 hops
  assert(mcBuf[2] == 0x11); // Public channel hash

  McDecoded mcOut;
  assert(mcDecodeFrame(mcBuf, mcLen, mcOut));
  assert(mcOut.payloadType == 5);
  assert(mcOut.hops == 0);
  assert(mcOut.decrypted);
  assert(mcOut.timestamp == 1700000000u);
  assert(std::string(mcOut.sender) == "TDECK-7F");
  assert(std::string(mcOut.text) == "Test MC over LoRa!");

  // Tampered MAC rejected
  mcBuf[mcLen - 1] ^= 0x01;
  McDecoded mcTampered;
  assert(mcDecodeFrame(mcBuf, mcLen, mcTampered));
  assert(!mcTampered.decrypted);

  // 5. Custom Meshtastic secondary channel (name + simple PSK K2)
  uint8_t mtK2[16];
  mtExpandSimplePsk(2, mtK2);
  assert(mtK2[15] == uint8_t(MT_DEFAULT_PSK[15] + 1));
  uint8_t mtSecBuf[256];
  size_t mtSecLen = mtEncodeText(mtSecBuf, sizeof(mtSecBuf), src, pktId + 1, "Private ops!", mtK2, "Darkwatch", 3);
  assert(mtSecLen > 16);
  MtDecoded mtSecOut, mtSecWrong;
  assert(mtDecodeFrame(mtSecBuf, mtSecLen, mtSecWrong, MT_DEFAULT_PSK, "LongFast") && !mtSecWrong.decrypted);
  assert(mtDecodeFrame(mtSecBuf, mtSecLen, mtSecOut, mtK2, "Darkwatch") && mtSecOut.decrypted);
  assert(std::string(mtSecOut.text) == "Private ops!");

  // 6. Custom MeshCore #hashtag channel derivation (Public, #darkwatch, darkwatch, raw 32-hex)
  uint8_t mcPub[16], mcTag1[16], mcTag2[16], mcHex[16];
  mcDeriveChannelPsk("Public", mcPub);
  assert(memcmp(mcPub, MC_PUBLIC_PSK, 16) == 0);
  mcDeriveChannelPsk("#Darkwatch", mcTag1);
  mcDeriveChannelPsk("darkwatch", mcTag2);
  assert(memcmp(mcTag1, mcTag2, 16) == 0);
  assert(memcmp(mcTag1, MC_PUBLIC_PSK, 16) != 0);
  uint8_t mcTagBuf[256];
  size_t mcTagLen = mcEncodeGrpTxt(mcTagBuf, sizeof(mcTagBuf), "M9-AIO", "Tag test!", 1700000001u, mcTag1);
  McDecoded mcTagOut, mcTagWrong;
  assert(mcDecodeFrame(mcTagBuf, mcTagLen, mcTagWrong, MC_PUBLIC_PSK) && !mcTagWrong.decrypted);
  assert(mcDecodeFrame(mcTagBuf, mcTagLen, mcTagOut, mcTag1) && mcTagOut.decrypted);
  assert(std::string(mcTagOut.sender) == "M9-AIO" && std::string(mcTagOut.text) == "Tag test!");
  mcDeriveChannelPsk("8b3387e9c5cdea6ac9e5edbaa115cd72", mcHex);
  assert(memcmp(mcHex, MC_PUBLIC_PSK, 16) == 0);

  // 7. MeshCore 2-byte & 3-byte path hash TX + 1-hop repeater echo RX decode
  uint8_t mc2Buf[256];
  size_t mc2Len = mcEncodeGrpTxt(mc2Buf, sizeof(mc2Buf), "TDECK-7802", "2-byte path!", 1700000005u, MC_PUBLIC_PSK, 2);
  assert(mc2Len >= 21 && mc2Buf[1] == 0x40); // bits 7..6 = 01 (2-byte), hops = 0
  // Simulate a MeshCore repeater forwarding it (appending 2-byte repeater hash 0xAB 0xCD, hops -> 1 => 0x41)
  uint8_t mc2Echo[256];
  mc2Echo[0] = mc2Buf[0];
  mc2Echo[1] = 0x41; // 2-byte hash, 1 hop
  mc2Echo[2] = 0xAB; mc2Echo[3] = 0xCD;
  memcpy(mc2Echo + 4, mc2Buf + 2, mc2Len - 2);
  McDecoded mc2Out;
  assert(mcDecodeFrame(mc2Echo, mc2Len + 2, mc2Out, MC_PUBLIC_PSK));
  assert(mc2Out.decrypted && mc2Out.pathHashBytes == 2 && mc2Out.hops == 1);
  assert(mc2Out.timestamp == 1700000005u && std::string(mc2Out.text) == "2-byte path!");

  // 8. Meshtastic want_ack=1 & ROUTING_APP (portnum=5) explicit ACK decode
  assert((mtBuf[12] & 0x08) != 0); // want_ack bit set by default
  uint8_t ackPb[16];
  size_t ap = 0;
  ackPb[ap++] = (1 << 3) | 0; ackPb[ap++] = 5; // portnum = ROUTING_APP (5)
  ackPb[ap++] = (2 << 3) | 2; ackPb[ap++] = 2; // payload len=2: Routing{error_reason=0}
  ackPb[ap++] = (3 << 3) | 0; ackPb[ap++] = 0; // error_reason = NONE (0)
  ackPb[ap++] = (6 << 3) | 5;                  // field 6 fixed32 request_id
  detail::wr32(ackPb + ap, pktId); ap += 4;
  uint8_t ackFrame[64];
  detail::wr32(ackFrame + 0, src);             // dest = original sender
  detail::wr32(ackFrame + 4, 0x99887766u);     // src = acknowledging router
  detail::wr32(ackFrame + 8, 0x00556677u);     // ack pkt id
  ackFrame[12] = (3 << 5) | 2;                 // 1 hop
  ackFrame[13] = mtChannelHash("LongFast", MT_DEFAULT_PSK);
  ackFrame[14] = 0; ackFrame[15] = 0;
  uint8_t ackNonce[16];
  mtNonce(0x00556677u, 0x99887766u, ackNonce);
  detail::aes128Ctr(MT_DEFAULT_PSK, ackNonce, ackPb, ackFrame + 16, ap);
  MtDecoded ackOut;
  assert(mtDecodeFrame(ackFrame, 16 + ap, ackOut));
  assert(ackOut.decrypted && ackOut.portnum == 5 && ackOut.requestId == pktId && ackOut.routingErr == 0 && ackOut.hops == 1);

  // 9. Regional LoRa band plans & Meshtastic djb2 slot derivation (US, EU_868, ANZ, EU_433)
  uint16_t slot = 0, nSlots = 0;
  float fUs = nexus::regions::mtCalcFreqMhz(0, 0, 0, slot, nSlots);
  assert(slot == 20 && nSlots == 104 && fUs > 906.87f && fUs < 906.88f);
  float fEu = nexus::regions::mtCalcFreqMhz(1, 0, 0, slot, nSlots);
  assert(slot == 1 && nSlots == 1 && fEu > 869.52f && fEu < 869.53f);
  // Official Meshtastic LONG_MODERATE hashes "LongMod" (DisplayFormatters.cpp) -> EU_868 slot 2 = 869.5875 MHz
  float fEuLm = nexus::regions::mtCalcFreqMhz(1, 5, 0, slot, nSlots);
  assert(slot == 2 && nSlots == 2 && fEuLm > 869.58f && fEuLm < 869.59f);
  float fAnz = nexus::regions::mtCalcFreqMhz(3, 0, 0, slot, nSlots);
  assert(slot == 20 && nSlots == 52 && fAnz > 919.87f && fAnz < 919.88f);
  float f433 = nexus::regions::mtCalcFreqMhz(5, 0, 0, slot, nSlots);
  assert(slot == 4 && nSlots == 4 && f433 > 433.87f && f433 < 433.88f);
  // EU/UK Narrow & US/CA SF8 MeshCore presets + Custom RF steppers
  assert(nexus::regions::MC_PRESETS[1].sf == 8 && nexus::regions::MC_PRESETS[1].cr == 8);
  assert(nexus::regions::MC_PRESETS[1].freqMhz > 869.61f && nexus::regions::MC_PRESETS[1].freqMhz < 869.62f);
  assert(nexus::regions::MC_PRESETS[6].sf == 8 && nexus::regions::MC_PRESETS[6].cr == 8);
  assert(nexus::regions::MT_PRESETS[6].sf == 12 && nexus::regions::MT_PRESETS[7].bwKhz == 500.0f);
  assert(nexus::regions::stepRfBw(62.5f, 1) == 125.0f && nexus::regions::stepRfBw(500.0f, 1) == 62.5f);
  assert(nexus::regions::stepRfPreamble(16, 1) == 24 && nexus::regions::stepRfPreamble(32, 1) == 8);

  // 10. Meshtastic 2.8+ presets (LongTurbo US Slot 14 = 908.750 MHz, MediumTurbo, Lite, Narrow, EU_866, EU_N_868)
  int8_t ltIdx = nexus::regions::findMtPresetByName("LongTurbo");
  assert(ltIdx == 8);
  assert(nexus::regions::MT_PRESETS[ltIdx].bwKhz == 500.0f &&
         nexus::regions::MT_PRESETS[ltIdx].sf == 11 &&
         nexus::regions::MT_PRESETS[ltIdx].cr == 8);
  float fUsLt = nexus::regions::mtCalcFreqMhz(0, uint8_t(ltIdx), 0, slot, nSlots);
  assert(slot == 14 && nSlots == 52 && fUsLt > 908.749f && fUsLt < 908.751f);
  assert(mtChannelHash("LongTurbo", MT_DEFAULT_PSK) != mtChannelHash("LongFast", MT_DEFAULT_PSK));

  int8_t mtIdx = nexus::regions::findMtPresetByName("MediumTurbo");
  assert(mtIdx == 9 && nexus::regions::MT_PRESETS[mtIdx].bwKhz == 500.0f &&
         nexus::regions::MT_PRESETS[mtIdx].sf == 9 && nexus::regions::MT_PRESETS[mtIdx].cr == 5);

  int8_t lifIdx = nexus::regions::findMtPresetByName("LiteFast");
  int8_t eu866Idx = nexus::regions::findRegionByCode("EU_866");
  assert(lifIdx == 10 && eu866Idx == 6);
  float fEu866_s1 = nexus::regions::mtCalcFreqMhz(uint8_t(eu866Idx), uint8_t(lifIdx), 1, slot, nSlots);
  float fEu866_s4 = nexus::regions::mtCalcFreqMhz(uint8_t(eu866Idx), uint8_t(lifIdx), 4, slot, nSlots);
  assert(nSlots == 4 && fEu866_s1 > 865.699f && fEu866_s1 < 865.701f && fEu866_s4 > 867.499f && fEu866_s4 < 867.501f);

  int8_t nfIdx = nexus::regions::findMtPresetByName("NarrowFast");
  int8_t eunIdx = nexus::regions::findRegionByCode("EU_N_868");
  assert(nfIdx == 12 && eunIdx == 7 && nexus::regions::MT_PRESETS[nfIdx].bwKhz == 62.5f &&
         nexus::regions::MT_PRESETS[nfIdx].cr == 6);
  float fEuNarrow = nexus::regions::mtCalcFreqMhz(uint8_t(eunIdx), uint8_t(nfIdx), 0, slot, nSlots);
  assert(nSlots == 3 && slot == 1 && fEuNarrow > 869.441f && fEuNarrow < 869.443f);

  // Official "LongMod" wire name + legacy "LongModerate" alias + Dual-MT 2.7/2.8 companion lookup
  assert(nexus::regions::findMtPresetByName("LongMod") == 5);
  assert(nexus::regions::findMtPresetByName("LongModerate") == 5);
  assert(nexus::regions::mtCompanion28Preset(0, 0) == 8);  // US LongFast -> LongTurbo
  assert(nexus::regions::mtCompanion28Preset(0, 8) == 0);  // US LongTurbo -> LongFast
  assert(nexus::regions::mtCompanion28Preset(1, 0) == -1); // EU_868 (250 kHz span) -> no 500 kHz companion

  // Preset channel auto-sync predicate preserves custom names
  assert(nexus::regions::isMtPresetChannelName(""));
  assert(nexus::regions::isMtPresetChannelName("LongFast"));
  assert(nexus::regions::isMtPresetChannelName("LongTurbo"));
  assert(nexus::regions::isMtPresetChannelName("NarrowSlow"));
  assert(!nexus::regions::isMtPresetChannelName("Darkwatch"));
  assert(!nexus::regions::isMtPresetChannelName("MyPrivateMesh"));

  // 11. Meshtastic 2.8 XEdDSA signed broadcast packet (Data field 10, wire type 2, 64-byte signature)
  uint8_t sigPb[128];
  size_t sp = 0;
  const char* msg28 = "Signed 2.8 LongTurbo broadcast!";
  size_t m28Len = strlen(msg28);
  sigPb[sp++] = (1 << 3) | 0; sigPb[sp++] = 1; // portnum = TEXT_MESSAGE_APP
  sigPb[sp++] = (2 << 3) | 2; sigPb[sp++] = uint8_t(m28Len);
  memcpy(sigPb + sp, msg28, m28Len); sp += m28Len;
  sigPb[sp++] = (10 << 3) | 2; // field 10 = Data.xeddsa_signature (bytes)
  sigPb[sp++] = 64;
  for (int i = 0; i < 64; ++i) sigPb[sp++] = uint8_t(0xA0 + (i & 0x3F));

  uint8_t sigFrame[160];
  detail::wr32(sigFrame + 0, 0xFFFFFFFFu);
  detail::wr32(sigFrame + 4, 0x2828BEEFu); // 2.8 pubkey-derived NodeNum
  detail::wr32(sigFrame + 8, 0x00280001u);
  sigFrame[12] = (3 << 5) | 3;
  sigFrame[13] = mtChannelHash("LongTurbo", MT_DEFAULT_PSK);
  sigFrame[14] = 0; sigFrame[15] = 0;
  uint8_t sigNonce[16];
  mtNonce(0x00280001u, 0x2828BEEFu, sigNonce);
  detail::aesCtr(MT_DEFAULT_PSK, 16, sigNonce, sigPb, sigFrame + 16, sp);

  MtDecoded sigOut, sigWrongCh;
  assert(mtDecodeFrame(sigFrame, 16 + sp, sigWrongCh, MT_DEFAULT_PSK, "LongFast") && !sigWrongCh.decrypted);
  assert(mtDecodeFrame(sigFrame, 16 + sp, sigOut, MT_DEFAULT_PSK, "LongTurbo") && sigOut.decrypted);
  assert(sigOut.portnum == 1 && sigOut.src == 0x2828BEEFu && std::string(sigOut.text) == msg28);

  // 11b. Meshtastic 2.8 AES-CCM channel AEAD (use_aead: hash ^ 0xAE, 12B tag, 8B AAD) + 10-byte varint
  {
    uint8_t aeadPb[128];
    size_t apb = 0;
    const char* aeadTxt = "Meshtastic 2.8 AEAD LongTurbo!";
    size_t aeadTxtLen = strlen(aeadTxt);
    aeadPb[apb++] = (1 << 3) | 0; aeadPb[apb++] = 1; // portnum = TEXT_MESSAGE_APP
    aeadPb[apb++] = (2 << 3) | 2; aeadPb[apb++] = uint8_t(aeadTxtLen);
    memcpy(aeadPb + apb, aeadTxt, aeadTxtLen); apb += aeadTxtLen;
    // Field 9 (Data.bitfield) encoded as a full 10-byte protobuf negative/64-bit varint (-1 -> low32 0xFFFFFFFF)
    aeadPb[apb++] = (9 << 3) | 0;
    for (int k = 0; k < 9; ++k) aeadPb[apb++] = 0xFF;
    aeadPb[apb++] = 0x01;

    uint8_t aeadFrame[160];
    const uint32_t aeadFrom = 0x28AEAD01u;
    const uint32_t aeadTo   = 0xFFFFFFFFu;
    const uint32_t aeadId   = 0x0028AEADu;
    detail::wr32(aeadFrame + 0, aeadTo);
    detail::wr32(aeadFrame + 4, aeadFrom);
    detail::wr32(aeadFrame + 8, aeadId);
    aeadFrame[12] = (3 << 5) | 3;
    aeadFrame[13] = mtAeadChannelHash("LongTurbo", MT_DEFAULT_PSK, 16);
    aeadFrame[14] = 0; aeadFrame[15] = 0;
    uint8_t ccmNonce[16], ccmAad[8];
    mtNonce(aeadId, aeadFrom, ccmNonce);
    detail::wr32(ccmAad + 0, aeadFrom);
    detail::wr32(ccmAad + 4, aeadTo);
    assert(detail::aesCcmEncrypt(MT_DEFAULT_PSK, 16, ccmNonce, ccmAad, sizeof(ccmAad),
                                 aeadPb, apb, aeadFrame + 16, MT_AEAD_TAG_LEN));
    const size_t aeadTotal = 16 + apb + MT_AEAD_TAG_LEN;

    MtDecoded aeadDec;
    assert(mtDecodeFrame(aeadFrame, aeadTotal, aeadDec, MT_DEFAULT_PSK, "LongTurbo", 16));
    assert(aeadDec.decrypted && aeadDec.aead && aeadDec.portnum == 1);
    assert(std::string(aeadDec.text) == aeadTxt);

    // Tampered tag byte must reject AEAD decryption
    aeadFrame[aeadTotal - 1] ^= 0x40;
    MtDecoded aeadBadTag;
    assert(mtDecodeFrame(aeadFrame, aeadTotal, aeadBadTag, MT_DEFAULT_PSK, "LongTurbo", 16));
    assert(!aeadBadTag.decrypted && !aeadBadTag.aead);
    aeadFrame[aeadTotal - 1] ^= 0x40;

    // Tampered destination header (in AAD!) must also reject AEAD authentication
    detail::wr32(aeadFrame + 0, 0x11223344u);
    MtDecoded aeadBadAad;
    assert(mtDecodeFrame(aeadFrame, aeadTotal, aeadBadAad, MT_DEFAULT_PSK, "LongTurbo", 16));
    assert(!aeadBadAad.decrypted);
  }

  // 12. RF Suite: SpectrumWaterfall + 256-pt Complex I/Q FFT (ESP-SDR IQ10) + Foxhunt 0-Hop Tracker
  nexus::rf::SpectrumWaterfall wf;
  wf.reset(902.0f, 928.0f, -122.0f, -42.0f);
  int ltBin = wf.freqToBin(908.750f);
  int mcBin = wf.freqToBin(910.525f);
  assert(ltBin >= 18 && ltBin <= 21);
  assert(mcBin > ltBin);
  int8_t sweep[nexus::rf::SPEC_BINS];
  for (int i = 0; i < nexus::rf::SPEC_BINS; ++i) sweep[i] = -114;
  sweep[ltBin] = -52;
  wf.pushSweep(sweep);
  assert(wf.sweeps == 1 && wf.peakBin == uint8_t(ltBin) && wf.peakDbm[ltBin] == -52);
  assert(wf.rowByAge(0)[ltBin] > 200 && wf.rowByAge(0)[0] < 40);

  // Synthetic ESP-SDR 16 MS/s IQ10 capture with strong DC offset + complex tone at +4.0 MHz (+64/256 Fs).
  // Hardware ESP-SDR outputs (I, -Q) (iq_invert=1), so wire Q is negated sin(phase).
  uint32_t iqWords[nexus::rf::FFT_N];
  for (int n = 0; n < nexus::rf::FFT_N; ++n) {
    float phase = 2.0f * 3.1415926535f * 64.0f * float(n) / float(nexus::rf::FFT_N);
    int iv = 120 + int(lroundf(280.0f * cosf(phase)));  // +120 DC offset should be removed
    int qv = -90 - int(lroundf(280.0f * sinf(phase)));  // hardware -Q wire orientation
    uint32_t i10 = uint32_t(iv) & 0x3FFu;
    uint32_t q10 = uint32_t(qv) & 0x3FFu;
    iqWords[n] = i10 | (q10 << 10);
  }
  int8_t fftBins[nexus::rf::SPEC_BINS];
  nexus::rf::iqWordsToSpectrum76(iqWords, fftBins); // default invertQ = true
  int maxB = 0;
  for (int b = 1; b < nexus::rf::SPEC_BINS; ++b) {
    if (fftBins[b] > fftBins[maxB]) maxB = b;
  }
  // +Fs/4 lands at ~3/4 across FFT-shifted [-Fs/2..+Fs/2) -> bin ~57 (+/-1), and DC bin ~38 stays quiet
  assert(maxB >= 55 && maxB <= 59);
  assert(fftBins[maxB] - fftBins[nexus::rf::SPEC_BINS / 2] >= 25);
  // Without Q negation (invertQ=false), the same hardware (I, -Q) word mirrors to -Fs/4 (~bin 19)
  int8_t fftMirror[nexus::rf::SPEC_BINS];
  nexus::rf::iqWordsToSpectrum76(iqWords, fftMirror, false);
  int mirMax = 0;
  for (int b = 1; b < nexus::rf::SPEC_BINS; ++b) {
    if (fftMirror[b] > fftMirror[mirMax]) mirMax = b;
  }
  assert(mirMax >= 17 && mirMax <= 21);

  // LoRa Foxhunt tracker: 0-hop direct filter ignores repeater echoes, detects WARMER & COLDER
  nexus::rf::FoxhuntTracker fox;
  fox.reset(0, "!1d77d9f7");
  // Multi-hop repeater echo from target must be ignored when directOnly=true
  assert(!fox.onPacket(0, "!1d77d9f7", 2, -48.0f, 9.0f, 1000u));
  assert(!fox.hasSignal && fox.relayIgnored == 1);
  // Wrong sender ignored
  assert(!fox.onPacket(0, "!deadbeef", 0, -55.0f, 7.0f, 1100u));
  // First 0-hop direct packet locks baseline
  assert(fox.onPacket(0, "!1d77d9f7", 0, -92.0f, -1.5f, 1200u));
  assert(fox.hasSignal && fox.trend == nexus::rf::FOX_WAIT);
  // Walking closer (-92 -> -78 dBm) triggers WARMER & updates BEST
  assert(fox.onPacket(0, "!1d77d9f7", 0, -78.0f, 6.5f, 2000u));
  assert(fox.trend == nexus::rf::FOX_WARMER && fox.bestRssi > -88.0f);
  assert(std::string(nexus::rf::loraSnrVerdict(fox.lastSnr)) == "CLEAN LOS");
  // Walking away (-78 -> -108 dBm) triggers COLDER while preserving BEST peak
  float savedBest = fox.bestRssi;
  assert(fox.onPacket(0, "!1d77d9f7", 0, -108.0f, -6.0f, 3000u));
  assert(fox.trend == nexus::rf::FOX_COLDER && fox.bestRssi == savedBest);
  fox.tickTimeout(40000u);
  assert(fox.trend == nexus::rf::FOX_LOST);

  // 13. v0.8.27: Dual-Mesh NodeTable<64>, NODEINFO/POSITION/ADVERT, Auto-ACK, Feistel IDs & BLE GFSK SDR
  {
    nexus::nodedb::NodeTable<64> db;
    db.clear();

    // 13a. Feistel non-repeating 32-bit packet ID permutation
    std::set<uint32_t> seenIds;
    for (uint32_t c = 0; c < 512; ++c) {
      uint32_t pid = detail::permutePacketId(MT_DEFAULT_PSK, c);
      assert(pid != 0);
      assert(seenIds.insert(pid).second);
    }

    // 13b. Meshtastic NODEINFO_APP encode -> decode -> TOFU NodeTable + Inbox callsign formatting
    uint8_t niFrame[160];
    const uint32_t peerId = 0x1D77D9F7u;
    size_t niLen = mtEncodeNodeInfo(niFrame, sizeof(niFrame), peerId, 0x00AA1122u, "LoneWolf", "WOLF");
    assert(niLen > 24);
    MtDecoded niDec;
    assert(mtDecodeFrame(niFrame, niLen, niDec) && niDec.decrypted && niDec.portnum == 4);
    assert(std::string(niDec.userLong) == "LoneWolf" && std::string(niDec.userShort) == "WOLF");

    uint8_t kFirst[32], kSecond[32];
    for (int i = 0; i < 32; ++i) { kFirst[i] = uint8_t(0x10 + i); kSecond[i] = uint8_t(0x90 + i); }
    db.upsertMtUser(peerId, niDec.userShort, niDec.userLong, 1, true, kFirst, -71.0f, 8.5f, 0, 100u);
    // Second advertisement with different key must NOT overwrite pinned TOFU key
    db.upsertMtUser(peerId, "WOLF", "LoneWolf", 1, true, kSecond, -69.0f, 9.0f, 0, 105u);
    const auto* mtNode = db.findMt(peerId);
    assert(mtNode && mtNode->hasPubKey && memcmp(mtNode->pubKey, kFirst, 32) == 0);

    char senderFmt[40];
    db.formatMtSender(peerId, senderFmt, sizeof(senderFmt));
    assert(std::string(senderFmt) == "LoneWolf (!d9f7)");
    assert(db.findBySenderLabel(0, "!1d77d9f7") == mtNode);
    assert(db.findBySenderLabel(0, senderFmt) == mtNode);

    // 13c. Meshtastic POSITION_APP (sfixed32 lat_i/lon_i + sint32 zigzag altitude_hae) + Haversine bearing
    uint8_t posBody[32];
    size_t pp = 0;
    const int32_t lat1 = 302672000;  // 30.2672000 N (Austin)
    const int32_t lon1 = -977431000; // -97.7431000 W
    const int32_t altHae = -42;      // negative HAE altitude tests zigzag decoding
    uint32_t zzAlt = (uint32_t(altHae) << 1) ^ uint32_t(altHae >> 31);
    posBody[pp++] = (1 << 3) | 5; detail::wr32(posBody + pp, uint32_t(lat1)); pp += 4;
    posBody[pp++] = (2 << 3) | 5; detail::wr32(posBody + pp, uint32_t(lon1)); pp += 4;
    posBody[pp++] = (9 << 3) | 0; pp += detail::writeVarint(posBody + pp, zzAlt);

    uint8_t posPb[64];
    size_t pbN = 0;
    posPb[pbN++] = (1 << 3) | 0; posPb[pbN++] = 3; // POSITION_APP
    posPb[pbN++] = (2 << 3) | 2; pbN += detail::writeVarint(posPb + pbN, uint32_t(pp));
    memcpy(posPb + pbN, posBody, pp); pbN += pp;

    uint8_t posFrame[96];
    detail::wr32(posFrame + 0, 0xFFFFFFFFu);
    detail::wr32(posFrame + 4, peerId);
    detail::wr32(posFrame + 8, 0x00BB3344u);
    posFrame[12] = (3 << 5) | 3;
    posFrame[13] = mtChannelHash("LongFast", MT_DEFAULT_PSK);
    posFrame[14] = 0; posFrame[15] = 0;
    uint8_t posNonce[16];
    mtNonce(0x00BB3344u, peerId, posNonce);
    detail::aesCtr(MT_DEFAULT_PSK, 16, posNonce, posPb, posFrame + 16, pbN);

    MtDecoded posDec;
    assert(mtDecodeFrame(posFrame, 16 + pbN, posDec) && posDec.decrypted && posDec.portnum == 3 && posDec.hasPos);
    assert(posDec.latE7 == lat1 && posDec.lonE7 == lon1 && posDec.altM == -42);
    db.upsertMtPosition(peerId, posDec.latE7, posDec.lonE7, posDec.altM, -68.0f, 9.5f, 0, 110u);
    assert(db.findMt(peerId)->hasPos);

    // Move ~500m due North (+0.0045 deg lat) -> ~500m N (0 deg)
    char rb[40];
    nexus::nodedb::formatRangeBearing(lat1, lon1, lat1 + 45000, lon1, rb, sizeof(rb));
    assert(std::string(rb).find("500m N") != std::string::npos);

    // 13d. MeshCore §11.7 / §13 ADVERT frame (payloadType=4, 100B header + flags/lat/lon/name)
    uint8_t mcAdv[160] = {0};
    mcAdv[0] = uint8_t((4u << 2) | 1u); // payloadType=4 (ADVERT), routeType=1 (FLOOD)
    mcAdv[1] = 0x00;                    // 1-byte path hash, 0 hops
    for (int i = 0; i < 32; ++i) mcAdv[2 + i] = uint8_t(0xC0 + i); // 32B Ed25519 pubkey
    detail::wr32(mcAdv + 34, 1735400000u);                         // timestamp LE32
    for (int i = 0; i < 64; ++i) mcAdv[38 + i] = uint8_t(0x55 ^ i); // 64B signature
    size_t ap2 = 102;
    mcAdv[ap2++] = uint8_t(2u | 0x10u | 0x80u); // Repeater (2) | has_lat_lon | has_name
    detail::wr32(mcAdv + ap2, uint32_t(30270000));  ap2 += 4; // lat_e6
    detail::wr32(mcAdv + ap2, uint32_t(-97740000)); ap2 += 4; // lon_e6
    const char* mcName = "GulfTower";
    memcpy(mcAdv + ap2, mcName, strlen(mcName)); ap2 += strlen(mcName);

    McDecoded advDec;
    assert(mcDecodeFrame(mcAdv, ap2, advDec) && advDec.decrypted && advDec.payloadType == 4);
    assert(advDec.advertType == 2 && advDec.hasPos && std::string(advDec.sender) == "GulfTower");
    assert(advDec.latE7 == 302700000 && advDec.lonE7 == -977400000);
    db.upsertMcAdvert(advDec.sender, advDec.advertType, advDec.pubkeyPrefix,
                      advDec.hasPos, advDec.latE7, advDec.lonE7, -61.0f, 10.0f, 0, 120u);
    assert(db.findBySenderLabel(1, "GulfTower") != nullptr);
    // v0.8.30: per-network node counts shown on Home cards ("MSGS · n NODES")
    assert(db.countNet(0) == 1 && db.countNet(1) == 1 && db.count() == 2);

    // 13e. Meshtastic Unicast Auto-ACK guards + AES-CTR & 2.8 AES-CCM ROUTING_APP ACK roundtrip
    const uint32_t myId = 0x44556677u;
    assert(!mtShouldAutoAck(mtOut, myId)); // broadcast must NOT auto-ack
    uint8_t dmFrame[128];
    size_t dmLen = mtEncodeText(dmFrame, sizeof(dmFrame), peerId, 0x00CC5566u, "Direct ping!",
                                MT_DEFAULT_PSK, "LongFast", 3, true, 16);
    detail::wr32(dmFrame + 0, myId); // unicast to myId
    MtDecoded dmDec;
    assert(mtDecodeFrame(dmFrame, dmLen, dmDec) && dmDec.decrypted);
    assert(mtShouldAutoAck(dmDec, myId));
    // Reject viaMqtt, self-originated, and ROUTING_APP responses (prevents ACK loops)
    MtDecoded mqttCopy = dmDec; mqttCopy.viaMqtt = true;
    assert(!mtShouldAutoAck(mqttCopy, myId));
    assert(!mtShouldAutoAck(dmDec, peerId));

    uint8_t ackWire[96];
    size_t ackWLen = mtEncodeRoutingAck(ackWire, sizeof(ackWire), myId, peerId, 0x00DD7788u,
                                        dmDec.pktId, MT_DEFAULT_PSK, "LongTurbo", 3, 16, true);
    assert(ackWLen > 28);
    MtDecoded ackAeadDec;
    assert(mtDecodeFrame(ackWire, ackWLen, ackAeadDec, MT_DEFAULT_PSK, "LongTurbo", 16));
    assert(ackAeadDec.decrypted && ackAeadDec.aead && ackAeadDec.portnum == 5);
    assert(ackAeadDec.dest == peerId && ackAeadDec.requestId == dmDec.pktId && ackAeadDec.routingErr == 0);
    // An ACK frame itself must never trigger another Auto-ACK even if wantAck were forced
    ackAeadDec.wantAck = true;
    assert(!mtShouldAutoAck(ackAeadDec, peerId));

    // 13f. 16 MS/s 1024-sample BLE GFSK Advertising Packet Detector (Ch 37 = 2402 MHz, LO = 2400 MHz)
    uint8_t bleBits[60] = {0};
    for (int i = 0; i < 8; ++i) bleBits[i] = uint8_t(i & 1); // preamble 0xAA LSB-first
    for (int i = 0; i < 32; ++i) bleBits[8 + i] = uint8_t((0x8E89BED6u >> i) & 1u);
    // PDU header: pduType = 0 (ADV_IND), pduLen = 18 (0x12), whitened for BLE channel 37
    uint8_t hdr16[16] = {0};
    const uint8_t pduLenByte = 18;
    for (int j = 0; j < 8; ++j) hdr16[8 + j] = uint8_t((pduLenByte >> j) & 1u);
    uint8_t lfsr[7] = {1, uint8_t((37 >> 5) & 1), uint8_t((37 >> 4) & 1), uint8_t((37 >> 3) & 1),
                       uint8_t((37 >> 2) & 1), uint8_t((37 >> 1) & 1), uint8_t(37 & 1)};
    for (int n = 0; n < 16; ++n) {
      uint8_t x = lfsr[6];
      bleBits[40 + n] = uint8_t(hdr16[n] ^ x);
      for (int i = 6; i > 0; --i) lfsr[i] = lfsr[i - 1];
      lfsr[0] = x;
      lfsr[4] ^= x;
    }

    uint32_t bleIq[nexus::rf::IQ_BURST_N];
    double phi = 0.25;
    static constexpr double kTwoPiD = 6.28318530717958647692;
    const int startSample = 48; // 3 bits lead-in inside 1024-sample window
    for (int k = 0; k < nexus::rf::IQ_BURST_N; ++k) {
      int bitIdx = (k - startSample) / 16;
      double fskMhz = 0.0;
      if (k >= startSample && bitIdx >= 0 && bitIdx < 58) {
        fskMhz = bleBits[bitIdx] ? +0.25 : -0.25; // +/-250 kHz BLE GFSK deviation
      }
      // Carrier at 2402 MHz with LO = 2400 MHz -> +2.0 MHz IF offset
      phi += kTwoPiD * (2.0 + fskMhz) / 16.0;
      int iv = 35 + int(lround(300.0 * cos(phi)));
      int qv = -20 - int(lround(300.0 * sin(phi))); // ESP-SDR hardware (I, -Q)
      bleIq[k] = (uint32_t(iv) & 0x3FFu) | ((uint32_t(qv) & 0x3FFu) << 10);
    }

    int8_t sdrBins[nexus::rf::SPEC_BINS];
    nexus::rf::SdrSignalStats sdrSt{};
    nexus::rf::iq1024ToSpectrum76AndClassify(bleIq, 2400, sdrBins, sdrSt, true);
    assert(sdrSt.bleDetected && sdrSt.bleChannel == 37 && sdrSt.blePduType == 0 && sdrSt.bleTotal == 1);
    assert(std::string(sdrSt.tag) == "BLE37 ADV_IND");

    // Un-negated Q (invertQ=false) must NOT false-trigger on inverted GFSK deviation
    uint8_t dummyCh = 0, dummyPdu = 0;
    assert(!nexus::rf::detectBleAdvInIq1024(bleIq, 2400, dummyCh, dummyPdu, false));

    // Classifier check: flat floor -> QUIET FLOOR, narrow 2448.0 MHz multiple of 8 MHz -> 8M CLK SPUR
    int8_t flatBins[nexus::rf::SPEC_BINS];
    for (int i = 0; i < nexus::rf::SPEC_BINS; ++i) flatBins[i] = -108;
    nexus::rf::SdrSignalStats floorSt{};
    nexus::rf::classifySdrSpectrum(2437, flatBins, floorSt);
    assert(std::string(floorSt.tag) == "QUIET FLOOR");

    flatBins[nexus::rf::SPEC_BINS / 2] = -64; // narrow spike right at center 2448.0 MHz (306 * 8 MHz)
    nexus::rf::SdrSignalStats spurSt{};
    nexus::rf::classifySdrSpectrum(2448, flatBins, spurSt);
    assert(spurSt.isClockSpur && std::string(spurSt.tag) == "8M CLK SPUR");

    // 13g. v0.8.28: Circular Inbox ALL / MT / MC filter counts & newest-first index mapping (with ring wrap)
    struct MockMsg { uint8_t net; int seq; };
    MockMsg ring[8]{};
    int head = 0, cnt = 0;
    auto pushMock = [&](uint8_t net, int seq) {
      ring[head] = {net, seq};
      head = (head + 1) % 8;
      if (cnt < 8) ++cnt;
    };
    // Push 10 interleaved MT (0) and MC (1) messages across an 8-slot ring so head wraps past 0
    for (int s = 1; s <= 10; ++s) pushMock(uint8_t(s % 2 == 0 ? 1 : 0), s);
    // Remaining 8 messages are seq 3..10 (4 MT: 9,7,5,3; 4 MC: 10,8,6,4)
    assert(cnt == 8 && head == 2);
    assert((nexus::nodedb::inboxCountFiltered<MockMsg, 8>(ring, head, cnt, nexus::nodedb::INBOX_ALL)) == 8);
    assert((nexus::nodedb::inboxCountFiltered<MockMsg, 8>(ring, head, cnt, nexus::nodedb::INBOX_MT))  == 4);
    assert((nexus::nodedb::inboxCountFiltered<MockMsg, 8>(ring, head, cnt, nexus::nodedb::INBOX_MC))  == 4);
    int mt0 = nexus::nodedb::inboxFilteredToRaw<MockMsg, 8>(ring, head, cnt, 0, nexus::nodedb::INBOX_MT);
    int mt3 = nexus::nodedb::inboxFilteredToRaw<MockMsg, 8>(ring, head, cnt, 3, nexus::nodedb::INBOX_MT);
    int mc0 = nexus::nodedb::inboxFilteredToRaw<MockMsg, 8>(ring, head, cnt, 0, nexus::nodedb::INBOX_MC);
    int mc3 = nexus::nodedb::inboxFilteredToRaw<MockMsg, 8>(ring, head, cnt, 3, nexus::nodedb::INBOX_MC);
    assert(mt0 >= 0 && ring[mt0].seq == 9 && mt3 >= 0 && ring[mt3].seq == 3);
    assert(mc0 >= 0 && ring[mc0].seq == 10 && mc3 >= 0 && ring[mc3].seq == 4);
    assert((nexus::nodedb::inboxFilteredToRaw<MockMsg, 8>(ring, head, cnt, 4, nexus::nodedb::INBOX_MT)) == -1);
    assert((nexus::nodedb::inboxFilteredToRaw<MockMsg, 8>(ring, head, cnt, -1, nexus::nodedb::INBOX_MC)) == -1);

    // 14. v0.8.29: Sky-Spy ASTM F3411 OpenDroneID (Beacon IE + NAN Action + BLE 0xFFFA) + UAV OUI + Geiger Cadence
    {
      // Build a 3-message ASTM F3411 MessagePack (BasicID + Location + System/Operator)
      uint8_t pack[3 + 3 * 25] = {0};
      pack[0] = (0x0Fu << 4) | 0x02u; // PACKED, proto v2
      pack[1] = 25;                   // SingleMessageSize = 25
      pack[2] = 3;                    // MsgPackSize = 3

      // Msg 0: BasicID (Serial Number = 1, Helicopter/Multirotor = 2)
      uint8_t* m0 = pack + 3;
      m0[0] = (0x00u << 4) | 0x02u;
      m0[1] = (1u << 4) | 2u;
      memcpy(m0 + 2, "1581F45TB23090012345", 20);

      // Msg 1: Location (Airborne = 2, EWDirection = 1 => +180 deg, SpeedMult = 0 => *0.25 m/s)
      uint8_t* m1 = pack + 3 + 25;
      m1[0] = (0x01u << 4) | 0x02u;
      m1[1] = (2u << 4) | 0x02u; // status=2 (Airborne), ewDir=1, speedMult=0
      m1[2] = 45;                // 45 + 180 = 225 deg (SW)
      m1[3] = 60;                // 60 * 0.25 = 15.0 m/s
      m1[4] = 4;                 // +2.0 m/s vertical
      detail::wr32(m1 + 5, uint32_t(302672000));   // 30.2672000 N
      detail::wr32(m1 + 9, uint32_t(-977431000));  // -97.7431000 W
      uint16_t encAltGeo = uint16_t((250 + 1000) * 2); // 250m HAE
      uint16_t encHeight = uint16_t((118 + 1000) * 2); // 118m AGL
      m1[15] = uint8_t(encAltGeo & 0xFF); m1[16] = uint8_t(encAltGeo >> 8);
      m1[17] = uint8_t(encHeight & 0xFF); m1[18] = uint8_t(encHeight >> 8);

      // Msg 2: System (Operator Live GNSS at 30.2650000, -97.7410000)
      uint8_t* m2 = pack + 3 + 50;
      m2[0] = (0x04u << 4) | 0x02u;
      m2[1] = 1u; // Live GNSS
      detail::wr32(m2 + 2, uint32_t(302650000));
      detail::wr32(m2 + 6, uint32_t(-977410000));

      // 14a. Wrap inside an 802.11 Beacon frame with ASD-STAN Vendor IE (FA:0B:BC / 0x0D) from DJI OUI 60:60:1F
      uint8_t bcn[200] = {0};
      bcn[0] = 0x80; // Beacon
      memset(bcn + 4, 0xFF, 6);
      const uint8_t djiMac[6] = {0x60, 0x60, 0x1F, 0xAA, 0xBB, 0xCC};
      memcpy(bcn + 10, djiMac, 6);
      memcpy(bcn + 16, djiMac, 6);
      size_t bo = 36; // after 24B mgmt hdr + 12B fixed beacon params
      bcn[bo++] = 0x00; bcn[bo++] = 7; memcpy(bcn + bo, "RID-UAV", 7); bo += 7;
      bcn[bo++] = 0xDD;
      bcn[bo++] = uint8_t(4 + 1 + sizeof(pack));
      bcn[bo++] = 0xFA; bcn[bo++] = 0x0B; bcn[bo++] = 0xBC; bcn[bo++] = 0x0D;
      bcn[bo++] = 0x07; // msg_counter
      memcpy(bcn + bo, pack, sizeof(pack)); bo += sizeof(pack);

      nexus::skyspy::SkyParsedFrame pf;
      assert(nexus::skyspy::parse80211MgmtFrame(bcn, bo, -54, 6, pf));
      assert(pf.isRemoteId && pf.isOuiMatch && std::string(pf.vendor) == "DJI");
      assert(std::string(pf.uasId) == "1581F45TB23090012345");
      assert(pf.hasPos && pf.latE7 == 302672000 && pf.lonE7 == -977431000);
      assert(pf.heightAglM == 118 && pf.altGeoM == 250);
      assert(pf.headingDeg == 225 && pf.speedMps > 14.9f && pf.speedMps < 15.1f);
      assert(pf.hasPilotPos && pf.pilotLatE7 == 302650000 && pf.pilotLonE7 == -977410000);

      // 14b. Wrap inside an 802.11 Wi-Fi NAN Action Frame (DA = 51:6F:9A:01:00:00, svc = 88:69:19:9D:92:09)
      uint8_t nan[200] = {0};
      nan[0] = 0xD0; // Action
      const uint8_t nanDa[6] = {0x51, 0x6F, 0x9A, 0x01, 0x00, 0x00};
      const uint8_t skydioMac[6] = {0x38, 0x1D, 0x14, 0x11, 0x22, 0x33};
      memcpy(nan + 4, nanDa, 6);
      memcpy(nan + 10, skydioMac, 6);
      nan[24] = 0x04; nan[25] = 0x09;
      nan[26] = 0x50; nan[27] = 0x6F; nan[28] = 0x9A; nan[29] = 0x13;
      size_t no = 30;
      nan[no++] = 0x03; // Service Descriptor Attribute
      uint16_t sdaLen = uint16_t(10 + 1 + sizeof(pack));
      nan[no++] = uint8_t(sdaLen & 0xFF); nan[no++] = uint8_t(sdaLen >> 8);
      const uint8_t svcId[6] = {0x88, 0x69, 0x19, 0x9D, 0x92, 0x09};
      memcpy(nan + no, svcId, 6); no += 6;
      nan[no++] = 0x01; // instance_id
      nan[no++] = 0x00; // requestor_instance_id
      nan[no++] = 0x10; // service_control (Service Info Present)
      nan[no++] = uint8_t(1 + sizeof(pack)); // service_info_length
      nan[no++] = 0x42; // message_counter
      memcpy(nan + no, pack, sizeof(pack)); no += sizeof(pack);

      nexus::skyspy::SkyParsedFrame nanPf;
      assert(nexus::skyspy::parse80211MgmtFrame(nan, no, -61, 6, nanPf));
      assert(nanPf.isRemoteId && std::string(nanPf.vendor) == "Skydio" && nanPf.heightAglM == 118);

      // 14c. Bluetooth LE Service Data (AD type 0x16, UUID 0xFFFA, App 0x0D) + non-drone Wi-Fi rejection
      uint8_t bleAdv[36] = {0};
      bleAdv[0] = uint8_t(1 + 4 + 25); // AD length
      bleAdv[1] = 0x16;                // Service Data - 16-bit UUID
      bleAdv[2] = 0xFA; bleAdv[3] = 0xFF; bleAdv[4] = 0x0D; bleAdv[5] = 0x01;
      memcpy(bleAdv + 6, m0, 25);
      nexus::skyspy::SkyParsedFrame blePf;
      assert(nexus::skyspy::parseBleAdvForOdid(bleAdv, sizeof(bleAdv), skydioMac, -67, blePf));
      assert(blePf.isRemoteId && std::string(blePf.uasId) == "1581F45TB23090012345");

      // Ordinary home router beacon must NOT trigger Sky-Spy
      uint8_t homeBcn[64] = {0};
      homeBcn[0] = 0x80;
      homeBcn[10] = 0xAA; homeBcn[11] = 0xBB; homeBcn[12] = 0xCC;
      homeBcn[36] = 0x00; homeBcn[37] = 8; memcpy(homeBcn + 38, "HomeWiFi", 8);
      nexus::skyspy::SkyParsedFrame homePf;
      assert(!nexus::skyspy::parse80211MgmtFrame(homeBcn, 46, -45, 1, homePf));

      // SkyTrackTable<16> upsert + recency ordering + Mesh Alert <= 118 chars
      nexus::skyspy::SkyTrackTable<16> skyDb;
      skyDb.clear();
      assert(skyDb.upsert(pf, 1000u));     // new track -> returns true
      assert(!skyDb.upsert(pf, 1200u));    // update same MAC -> returns false
      assert(skyDb.upsert(nanPf, 1500u));  // second aircraft -> returns true
      assert(skyDb.count() == 2 && skyDb.remoteIdCount() == 2);
      assert(std::string(skyDb.byRecency(0)->vendor) == "Skydio");
      char alertStr[120];
      nexus::skyspy::formatSkyMeshAlert(*skyDb.byRecency(1), alertStr, sizeof(alertStr));
      assert(std::string(alertStr).find("[SKY] RID") == 0 && strlen(alertStr) < 118);

      // 14d. ouispy-foxhunter continuous Geiger cadence intervals & stale cutoff
      nexus::rf::FoxhuntTracker gFox;
      gFox.reset(0, "!1d77d9f7");
      uint16_t hz = 0;
      assert(!gFox.pollGeigerTick(100u, hz)); // silent before first lock
      gFox.onPacket(0, "!1d77d9f7", 0, -48.0f, 9.0f, 1000u); // ~96% -> 55 ms rapid-fire
      assert(gFox.pollGeigerTick(1000u, hz) && hz > 1700);
      assert(!gFox.pollGeigerTick(1020u, hz)); // too soon (< 55 ms)
      assert(gFox.pollGeigerTick(1060u, hz));  // >= 55 ms fires next tick!
      assert(!gFox.pollGeigerTick(20000u, hz)); // > 15s stale auto-silences Geiger!

      // 14e. v0.8.31: Semver comparison & short badge digits for quiet OTA auto-check
      assert(nexus::nodedb::isNewerVersion("0.8.32-aio", "0.8.31-aio"));
      assert(nexus::nodedb::isNewerVersion("0.9.0-comm", "0.8.31-comm"));
      assert(nexus::nodedb::isNewerVersion("1.0.0", "0.99.99-aio"));
      assert(!nexus::nodedb::isNewerVersion("0.8.31-aio", "0.8.31-aio"));
      assert(!nexus::nodedb::isNewerVersion("0.8.30-aio", "0.8.31-aio"));
      assert(!nexus::nodedb::isNewerVersion("", "0.8.31-aio"));
      char sv[12];
      nexus::nodedb::shortVersionDigits("0.8.32-comm", sv, sizeof(sv));
      assert(std::string(sv) == "0.8.32");
    }
  }

  // Print hex vectors for cross-verification against Python Bridge/lora_wire.py + Bridge/delivery.py
  mcBuf[mcLen - 1] ^= 0x01; // restore
  std::printf("MT_HEX=");
  for (size_t i = 0; i < mtLen; ++i) std::printf("%02x", mtBuf[i]);
  std::printf("\nMC_HEX=");
  for (size_t i = 0; i < mcLen; ++i) std::printf("%02x", mcBuf[i]);
  std::printf("\nMC_DARKWATCH_KEY=");
  for (int i = 0; i < 16; ++i) std::printf("%02x", mcTag1[i]);
  std::printf("\nPASS mesh_codec C++20 assertions\n");
  return 0;
}
