// Controllers that refuse GET_DESCRIPTOR(HID) (2563:0575, 3537:2106, reports of 2026-12-15) and
// descriptors with many usages in a row (ShanWan, "error 4"). From X360Remap/ :
//   g++ -std=c++11 -I. -o test_hid_fallback tests/test_hid_fallback.cpp hid_parser.cpp && ./test_hid_fallback
#include "../hid_parser.h"
#include "../usb.h"
#include <cstdio>
#include <vector>
bool CALLBACK_HIDParser_FilterHIDReportItem(HID_ReportItem_t* const i) { return i->ItemType == HID_REPORT_ITEM_In; }
static int g_fail = 0;
#define CHECK(x) do { if (!(x)) { printf("FAILED line %d: %s\n", __LINE__, #x); g_fail++; } } while (0)

static int Items(const std::vector<uint8_t>& d) {   // -1: parse error
	HID_ReportInfo_t* info = 0;
	if (USB_ProcessHIDReport(d.data(), (uint16_t)d.size(), &info) != HID_PARSE_Successful || !info) return -1;
	const int n = info->TotalReportItems;
	USB_FreeReportInfo(info);
	return n;
}

int main() {
	// 4 axes + 12 buttons
	const uint8_t pad[] = { 0x05,0x01,0x09,0x05,0xA1,0x01, 0x15,0x00,0x26,0xFF,0x00,0x75,0x08,0x95,0x04,
		0x09,0x30,0x09,0x31,0x09,0x32,0x09,0x35,0x81,0x02,
		0x05,0x09,0x19,0x01,0x29,0x0C,0x25,0x01,0x75,0x01,0x95,0x0C,0x81,0x02, 0x75,0x04,0x95,0x01,0x81,0x03, 0xC0 };
	std::vector<uint8_t> d(pad, pad + sizeof(pad));
	CHECK(Items(d) == 16);
	d.resize(HID_REPORT_DESC_FALLBACK_LEN, 0);   // unknown length: the answer is followed by zeros
	CHECK(Items(d) == 16);

	// 12 buttons listed one by one
	std::vector<uint8_t> u;
	const uint8_t head[] = { 0x05,0x09,0xA1,0x01,0x15,0x00,0x25,0x01,0x75,0x01,0x95,0x0C };
	u.assign(head, head + sizeof(head));
	for (uint8_t b = 1; b <= 12; b++) { u.push_back(0x09); u.push_back(b); }
	const uint8_t tail[] = { 0x81,0x02,0xC0 };
	u.insert(u.end(), tail, tail + sizeof(tail));
	CHECK(Items(u) == 12);

	// the length read from the configuration descriptor: interface, then HID descriptor (little-endian)
	uint8_t cfg[18] = { 9,4,0,0,2,3,0,0,0,  9,0x21,0x11,0x01,0,1,0x22,0x89,0x01 };
	CHECK(HidReportLengthAfterInterface(cfg) == 0x189);
	cfg[10] = 5;  CHECK(HidReportLengthAfterInterface(cfg) == 0);   // an endpoint follows, not a HID descriptor
	cfg[10] = 0x21; cfg[15] = 0x23; CHECK(HidReportLengthAfterInterface(cfg) == 0);   // not a report descriptor
	cfg[15] = 0x22; cfg[17] = 0x7F; CHECK(HidReportLengthAfterInterface(cfg) == 0);   // absurd length
	printf(g_fail ? "%d FAILED\n" : "hid fallback: all passed\n", g_fail);
	return g_fail != 0;
}
