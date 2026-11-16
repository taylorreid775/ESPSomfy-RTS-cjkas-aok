#include "Aok.h"
#include "Somfy.h"

uint16_t aokChannelMask(uint8_t channel) {
  if (channel < 1) channel = 1;
  if (channel > 16) channel = 16;
  // First address byte carries channels 1-8 (LSB = channel 1). Second byte is 9-16.
  if (channel <= 8)
    return static_cast<uint16_t>(1 << (channel - 1)) << 8;
  return static_cast<uint16_t>(1 << (channel - 9));
}

uint8_t aokMaskToChannel(uint16_t mask) {
  uint8_t hi = (mask >> 8) & 0xFF;
  uint8_t lo = mask & 0xFF;
  if (hi != 0) {
    for (uint8_t i = 0; i < 8; i++) {
      if (hi & (1 << i)) return i + 1;
    }
  }
  if (lo != 0) {
    for (uint8_t i = 0; i < 8; i++) {
      if (lo & (1 << i)) return i + 9;
    }
  }
  return 0;
}

bool aokChannelMatches(uint8_t shadeChannel, uint16_t frameMask) {
  if (frameMask == 0xFFFF || frameMask == 0) return true; // broadcast or unmasked
  uint16_t shadeMask = aokChannelMask(shadeChannel);
  return (frameMask & shadeMask) != 0;
}

void aokEncodeBits(uint32_t remoteId, uint8_t channel, uint8_t command, uint8_t bits[AOK_BIT_COUNT]) {
  uint8_t frame[8];
  uint16_t addr = aokChannelMask(channel);
  frame[0] = 0xA3;
  frame[1] = static_cast<uint8_t>((remoteId >> 16) & 0xFF);
  frame[2] = static_cast<uint8_t>((remoteId >> 8) & 0xFF);
  frame[3] = static_cast<uint8_t>(remoteId & 0xFF);
  frame[4] = static_cast<uint8_t>((addr >> 8) & 0xFF);
  frame[5] = static_cast<uint8_t>(addr & 0xFF);
  frame[6] = command;
  frame[7] = static_cast<uint8_t>((frame[1] + frame[2] + frame[3] + frame[4] + frame[5] + frame[6]) & 0xFF);
  for (uint8_t i = 0; i < 64; i++) {
    bits[i] = (frame[i / 8] >> (7 - (i % 8))) & 0x01;
  }
  bits[64] = 1;
}

static void aokHigh(uint32_t pinMask, uint16_t us) {
  REG_WRITE(GPIO_OUT_W1TS_REG, pinMask);
  delayMicroseconds(us);
}

static void aokLow(uint32_t pinMask, uint16_t us) {
  REG_WRITE(GPIO_OUT_W1TC_REG, pinMask);
  delayMicroseconds(us);
}

void aokTransmit(uint8_t gpioPin, const uint8_t bits[AOK_BIT_COUNT]) {
  uint32_t pinMask = 1u << gpioPin;
  aokHigh(pinMask, AOK_AGC1_US);
  aokLow(pinMask, AOK_AGC2_US);
  for (uint8_t i = 0; i < AOK_BIT_COUNT; i++) {
    if (bits[i]) {
      aokHigh(pinMask, AOK_LONG_US);
      aokLow(pinMask, AOK_SHORT_US);
    } else {
      aokHigh(pinMask, AOK_SHORT_US);
      aokLow(pinMask, AOK_LONG_US);
    }
  }
  aokLow(pinMask, AOK_SILENCE_US);
}

// A-OK RX Decoder State Machine
enum class aok_rx_state_t : uint8_t {
  IDLE = 0,
  WAIT_AGC2,
  WAIT_BIT_P1,
  WAIT_BIT_P2
};

static aok_rx_state_t aok_state = aok_rx_state_t::IDLE;
static uint16_t aok_p1_dur = 0;
static uint8_t aok_cpt_bits = 0;
static uint8_t aok_payload[8];
static uint8_t aok_inv_payload[8];
static uint8_t aok_bit64 = 0;
static uint8_t aok_inv_bit64 = 0;
static unsigned int aok_pulses[MAX_TIMINGS];
static uint16_t aok_pulse_count = 0;

bool RECEIVE_ATTR aokProcessPulse(uint32_t duration, bool wasHigh, somfy_rx_t *out_rx) {
  // If an AGC1 pulse (nominal 5300us, allow 3500-7500us) arrives at any time, re-sync as AGC1
  if (duration >= 3500 && duration <= 7500) {
    aok_state = aok_rx_state_t::WAIT_AGC2;
    aok_pulse_count = 0;
    aok_pulses[aok_pulse_count++] = duration;
    return false;
  }

  switch (aok_state) {
    case aok_rx_state_t::IDLE:
      break;

    case aok_rx_state_t::WAIT_AGC2:
      // AGC2 pulse (nominal 530us, allow 200-1000us)
      if (duration >= 200 && duration <= 1000) {
        aok_state = aok_rx_state_t::WAIT_BIT_P1;
        aok_cpt_bits = 0;
        aok_bit64 = 0;
        aok_inv_bit64 = 0;
        memset(aok_payload, 0, sizeof(aok_payload));
        memset(aok_inv_payload, 0, sizeof(aok_inv_payload));
        if (aok_pulse_count < MAX_TIMINGS) aok_pulses[aok_pulse_count++] = duration;
      } else {
        aok_state = aok_rx_state_t::IDLE;
      }
      break;

    case aok_rx_state_t::WAIT_BIT_P1:
      // First pulse of a bit (nominal 270-565us, allow 120-850us)
      if (duration >= 120 && duration <= 850) {
        aok_p1_dur = duration;
        aok_state = aok_rx_state_t::WAIT_BIT_P2;
        if (aok_pulse_count < MAX_TIMINGS) aok_pulses[aok_pulse_count++] = duration;
      } else {
        aok_state = aok_rx_state_t::IDLE;
      }
      break;

    case aok_rx_state_t::WAIT_BIT_P2:
      // Second pulse of a bit
      if (duration >= 120 && duration <= 850) {
        uint16_t period = aok_p1_dur + duration;
        if (period >= 500 && period <= 1300) {
          uint8_t bit = (aok_p1_dur > duration) ? 1 : 0;
          uint8_t inv_bit = 1 - bit;
          if (aok_cpt_bits < 64) {
            aok_payload[aok_cpt_bits / 8] |= (bit << (7 - (aok_cpt_bits % 8)));
            aok_inv_payload[aok_cpt_bits / 8] |= (inv_bit << (7 - (aok_cpt_bits % 8)));
          } else if (aok_cpt_bits == 64) {
            aok_bit64 = bit;
            aok_inv_bit64 = inv_bit;
          }
          aok_cpt_bits++;
          if (aok_pulse_count < MAX_TIMINGS) aok_pulses[aok_pulse_count++] = duration;

          if (aok_cpt_bits >= 65) {
            aok_state = aok_rx_state_t::IDLE;
            // Frame is complete - validate preamble, trailing bit, and checksum
            // First check standard polarity
            bool valid = false;
            uint8_t *chosen_payload = nullptr;
            if (aok_payload[0] == 0xA3 && aok_bit64 == 1) {
              uint8_t csum = (aok_payload[1] + aok_payload[2] + aok_payload[3] +
                              aok_payload[4] + aok_payload[5] + aok_payload[6]) & 0xFF;
              if (csum == aok_payload[7]) {
                valid = true;
                chosen_payload = aok_payload;
              }
            }
            if (!valid && aok_inv_payload[0] == 0xA3 && aok_inv_bit64 == 1) {
              uint8_t csum = (aok_inv_payload[1] + aok_inv_payload[2] + aok_inv_payload[3] +
                              aok_inv_payload[4] + aok_inv_payload[5] + aok_inv_payload[6]) & 0xFF;
              if (csum == aok_inv_payload[7]) {
                valid = true;
                chosen_payload = aok_inv_payload;
              }
            }
            if (valid && chosen_payload) {
              if (out_rx) {
                out_rx->clear();
                out_rx->proto = radio_proto::AOK;
                out_rx->bit_length = 65;
                memcpy(out_rx->payload, chosen_payload, 8);
                out_rx->pulseCount = aok_pulse_count;
                memcpy(out_rx->pulses, aok_pulses, aok_pulse_count * sizeof(unsigned int));
              }
              return true;
            }
          } else {
            aok_state = aok_rx_state_t::WAIT_BIT_P1;
          }
        } else {
          aok_state = aok_rx_state_t::IDLE;
        }
      } else {
        aok_state = aok_rx_state_t::IDLE;
      }
      break;
  }
  return false;
}
