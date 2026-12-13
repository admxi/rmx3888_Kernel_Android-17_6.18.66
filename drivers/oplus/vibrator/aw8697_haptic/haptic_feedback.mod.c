#include <linux/module.h>
#include <linux/export-internal.h>
#include <linux/compiler.h>

MODULE_INFO(name, KBUILD_MODNAME);

__visible struct module __this_module
__section(".gnu.linkonce.this_module") = {
	.name = KBUILD_MODNAME,
	.init = init_module,
#ifdef CONFIG_MODULE_UNLOAD
	.exit = cleanup_module,
#endif
	.arch = MODULE_ARCH_INIT,
};

KSYMTAB_FUNC(oplus_haptic_track_dev_err, "");
SYMBOL_FLAGS(oplus_haptic_track_dev_err, 0x00);
KSYMTAB_FUNC(oplus_haptic_track_fre_cail, "");
SYMBOL_FLAGS(oplus_haptic_track_fre_cail, 0x00);
KSYMTAB_FUNC(oplus_haptic_track_mem_alloc_err, "");
SYMBOL_FLAGS(oplus_haptic_track_mem_alloc_err, 0x00);

SYMBOL_CRC(oplus_haptic_track_dev_err, 0xafe47180);
SYMBOL_CRC(oplus_haptic_track_fre_cail, 0xbb7c28b9);
SYMBOL_CRC(oplus_haptic_track_mem_alloc_err, 0x087f9ad6);

static const struct modversion_info ____versions[]
__used __section("__versions") = {
};

MODULE_INFO(depends, "");

