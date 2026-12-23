#include <cassert>
#include <cstdio>
#include <cstring>
#include <string>

#include "../include/mesh_codec.h"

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
