#include <cassert>
#include <cstdio>
#include <cstring>
#include <string>

#include "../include/mesh_codec.h"
#include "../include/radio_regions.h"
#include "../include/rf_tools.h"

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

  // Synthetic ESP-SDR 16 MS/s IQ10 capture with strong DC offset + complex tone at +4.0 MHz (+64/256 Fs)
  uint32_t iqWords[nexus::rf::FFT_N];
  for (int n = 0; n < nexus::rf::FFT_N; ++n) {
    float phase = 2.0f * 3.1415926535f * 64.0f * float(n) / float(nexus::rf::FFT_N);
    int iv = 120 + int(lroundf(280.0f * cosf(phase))); // +120 DC offset should be removed
    int qv = -90 + int(lroundf(280.0f * sinf(phase)));
    uint32_t i10 = uint32_t(iv) & 0x3FFu;
    uint32_t q10 = uint32_t(qv) & 0x3FFu;
    iqWords[n] = i10 | (q10 << 10);
  }
  int8_t fftBins[nexus::rf::SPEC_BINS];
  nexus::rf::iqWordsToSpectrum76(iqWords, fftBins);
  int maxB = 0;
  for (int b = 1; b < nexus::rf::SPEC_BINS; ++b) {
    if (fftBins[b] > fftBins[maxB]) maxB = b;
  }
  // +Fs/4 lands at ~3/4 across FFT-shifted [-Fs/2..+Fs/2) -> bin ~57 (+/-1), and DC bin ~38 stays quiet
  assert(maxB >= 55 && maxB <= 59);
  assert(fftBins[maxB] - fftBins[nexus::rf::SPEC_BINS / 2] >= 25);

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
