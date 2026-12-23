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

  // Print hex vectors for cross-verification against Python Bridge/lora_wire.py + Bridge/delivery.py
  mcBuf[mcLen - 1] ^= 0x01; // restore
  std::printf("MT_HEX=");
  for (size_t i = 0; i < mtLen; ++i) std::printf("%02x", mtBuf[i]);
  std::printf("\nMC_HEX=");
  for (size_t i = 0; i < mcLen; ++i) std::printf("%02x", mcBuf[i]);
  std::printf("\nPASS mesh_codec C++20 assertions\n");
  return 0;
}
