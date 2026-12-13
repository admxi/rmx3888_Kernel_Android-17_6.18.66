# SPDX-License-Identifier: GPL-2.0-only
# OPPO/Awinic AW8697 haptic — 拆成三个独立模块（与厂商原始构建一致）
ccflags-y += -DOPLUS_FEATURE_CHG_BASIC

obj-$(CONFIG_OPLUS_VIBRATOR_AW8697) += aw8697.o
obj-$(CONFIG_OPLUS_VIBRATOR_AW8697) += haptic.o
haptic-objs := aw8692x.o aw869xx.o haptic_hv.o
obj-$(CONFIG_OPLUS_VIBRATOR_AW8697) += haptic_feedback.o
