#include "cdc.hpp"
#include "usb_otg.h"
#include "ux_api.h"
#include "ux_device_class_cdc_acm.h"
#include <cstdint>

extern "C" {
UINT MX_USBX_Init(void);
extern UX_SLAVE_CLASS_CDC_ACM *cdc;
}

static void delay_usb(uint32_t ms)
{
    uint32_t t = HAL_GetTick();
    while (HAL_GetTick() - t < ms)
        ux_system_tasks_run();
}

void Cdc::Init()
{
    MX_USB1_OTG_HS_PCD_Init();
    MX_USBX_Init();
    HAL_PCD_Start(&hpcd_USB_OTG_HS1);
    delay_usb(1000);
}

Cdc::Status Cdc::read(uint8_t *buf, uint32_t len, uint32_t *received)
{
    auto res = Error;
    if (cdc == UX_NULL) {
        return res;
    }

    uint32_t retLen = 0;
    uint16_t ret = ux_device_class_cdc_acm_read_run(cdc, buf, len, &retLen);
    res = (ret == UX_STATE_NEXT && retLen > 0) ? Done : Wait;
    if (received != nullptr) {
        *received = (res == Done) ? retLen : 0;
    }
    return res;
}

Cdc::Status Cdc::write(uint8_t *buf, uint32_t len)
{
    auto res = Error;
    if (cdc == UX_NULL) {
        return res;
    }

    uint32_t retLen = 0;
    uint16_t ret = _ux_device_class_cdc_acm_write_run(cdc, buf, len, &retLen);
    if (ret == UX_STATE_NEXT) {
        res = Done;
    } else if (ret == UX_STATE_WAIT) {
        res = Wait;
    }
    return res;
}