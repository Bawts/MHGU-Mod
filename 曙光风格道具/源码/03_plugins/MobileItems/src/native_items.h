// Verified against GU 1.4 sub_602F80F8. Preserve GU inventory, prop,
// projectile, status and event timing for non-medicine carriers.
static bool mobile_native_item(unsigned action, unsigned item)
{
    switch (action) {
    case 86: case 87:
        return (item >= 49 && item <= 53) || (item >= 359 && item <= 361) ||
               item == 371 || item == 372;
    case 15: case 16:
        return (item >= 63 && item <= 68) || (item >= 70 && item <= 76) ||
               item == 78 || item == 251 || item == 317 || item == 1722 || item == 1723;
    default: return false;
    }
}
