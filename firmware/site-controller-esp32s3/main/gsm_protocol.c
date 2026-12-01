#include "gsm_protocol.h"
#include <ctype.h>
#include <stdio.h>
#include <string.h>

static bool copy_digits(char *out, size_t capacity, const char *src,
                        size_t min_length, size_t max_length, bool allow_plus) {
  size_t used = 0;
  while (*src == ' ' || *src == '\t') src++;
  if (allow_plus && *src == '+') out[used++] = *src++;
  const char *digits = src;
  while (*src && *src != '"' && *src != ',' && *src != ' ' && *src != '\t') {
    if (!isdigit((unsigned char)*src) || used + 1 >= capacity) return false;
    out[used++] = *src++;
  }
  size_t count = (size_t)(src - digits);
  if (count < min_length || count > max_length || (*src && *src != '"' && *src != ',' && *src != ' ' && *src != '\t'))
    return false;
  out[used] = '\0';
  return true;
}

bool gsm_phone_valid(const char *phone) {
  if (!phone || phone[0] != '+') return false;
  size_t len = strlen(phone);
  if (len < 9 || len > 16 || phone[1] == '0') return false;
  for (size_t i=1; i<len; i++) if (phone[i] < '0' || phone[i] > '9') return false;
  return true;
}
bool gsm_message_valid(const char *message) {
  if (!message || !*message || strlen(message) > 140) return false;
  for (const unsigned char *p=(const unsigned char *)message; *p; p++) {
    // Deliberately a restricted GSM-7 subset, no Ctrl-Z/ESC/AT injection or extensions.
    if (*p != ' ' && *p != '.' && *p != ':' && *p != '-' &&
        !(*p >= '0' && *p <= '9') && !(*p >= 'A' && *p <= 'Z') &&
        !(*p >= 'a' && *p <= 'z')) return false;
  }
  return true;
}
static void parse_identity_line(gsm_response_t *r) {
  if (!strcmp(r->line, "+CPIN: READY")) r->sim_ready = true;
  if (!strncmp(r->line, "+CCID:", 6) || !strncmp(r->line, "+ICCID:", 7)) {
    const char *value = strchr(r->line, ':');
    if (value) (void)copy_digits(r->iccid, sizeof(r->iccid), value + 1, 19, 22, false);
  } else if (r->line[0] >= '0' && r->line[0] <= '9') {
    char value[20] = {0};
    if (copy_digits(value, sizeof(value), r->line, 14, 16, false))
      memcpy(r->imsi, value, sizeof(r->imsi));
  }
  if (!strncmp(r->line, "+CNUM:", 6)) {
    const char *comma = strchr(r->line, ',');
    const char *quote = comma ? strchr(comma, '"') : NULL;
    if (quote) (void)copy_digits(r->msisdn, sizeof(r->msisdn), quote + 1, 9, 16, true);
  }
  int rssi = -1, ber = -1, used = 0;
  if (sscanf(r->line, "+CSQ: %d,%d%n", &rssi, &ber, &used) == 2 &&
      !r->line[used] && rssi >= 0 && rssi <= 31 && ber >= 0 && ber <= 99) {
    r->signal_rssi = rssi;
    r->signal_ber = ber;
    r->signal_valid = true;
  }
}
void gsm_response_feed(gsm_response_t *r, char byte) {
  if (byte == '>' && r->used == 0 && !r->overflow) r->prompt = true;
  if (byte == '\r') return;
  if (byte != '\n') {
    if (r->used + 1 < sizeof(r->line)) r->line[r->used++] = byte;
    else r->overflow = true;
    return;
  }
  r->line[r->used] = 0;
  if (!r->overflow) {
    if (!strcmp(r->line, "OK")) r->ok = true;
    if (!strcmp(r->line, "ERROR") || !strncmp(r->line, "+CMS ERROR:", 11) ||
        !strncmp(r->line, "+CME ERROR:", 11)) r->error = true;
    int n=-1, stat=-1, used=0;
    // Query response requires both mode and status, never an unsolicited one-field URC.
    if (sscanf(r->line, "+CREG: %d,%d%n", &n, &stat, &used) == 2 &&
        n >= 0 && n <= 2 && (stat == 1 || stat == 5) &&
        (!r->line[used] || r->line[used] == ',')) r->registered = true;
    int reference=-1;
    used=0;
    if (sscanf(r->line, "+CMGS: %d%n", &reference, &used) == 1 &&
        reference >= 0 && !r->line[used]) r->sms_reference = true;
    parse_identity_line(r);
  }
  r->used = 0; r->overflow = false;
}
