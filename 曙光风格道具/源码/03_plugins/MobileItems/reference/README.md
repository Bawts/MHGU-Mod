# 崛起移动用药 · Rise Mobile Medicine

**v2.0.0-Recomp** · MHGU 1.4.0 · Windows Recomp 0.21.2 · Forge 2.0.0

[中文](#中文) · [English](#english)

## 中文

从 GU 原生道具栏用药后，推左摇杆步行，按住冲刺键奔跑，松开冲刺键可继续走路喝药。回复药和回复药 G 分段生效，古老秘药消耗一枚并恢复体力和耐力。

下载源码后按下面的命令构建。退出游戏，将生成的 build/romfs 放进 MHGURecomp/mods/Rise Mobile Medicine/。从旧独立轮盘版升级时先移走旧 MOD 目录。卸载时退出游戏并移走本 MOD 目录。[下载源码](https://github.com/Akumi-xu/MHGU-Rise-Mobile-Medicine/archive/refs/tags/v2.0.0-Recomp.zip) · [版本说明](https://github.com/Akumi-xu/MHGU-Rise-Mobile-Medicine/releases/tag/v2.0.0-Recomp)

构建需要自己的《怪物猎人 崛起：曙光》Switch 版 romfs 转储、Python 3.10 或更新版本、requirements.txt 所列的 zstandard 0.25.0，以及 ARM32 交叉编译器 arm-none-eabi-gcc。实测使用 Python 3.13 和 xPack GCC 15.2.1。构建器从 patch_001 和 patch_011 两个 PAK 读取动作。生成的 NRO 和游戏资源保留在本机。[xPack GCC 安装指南](https://xpack-dev-tools.github.io/arm-none-eabi-gcc-xpack/docs/install/)

~~~powershell
# 如果编译器未加入 PATH，可设置 ARM_CC
$env:ARM_CC = 'C:\toolchain\bin\arm-none-eabi-gcc.exe'
python build.py --sunbreak-romfs 'D:\your-sunbreak-dump\romfs'
~~~

实测使用 Windows Recomp 0.21.2／Forge 2.0.0 的任务 30237 和副本存档。原版盾斧独装及崛起风格盾斧合并 R 共装均验证了步行切到奔跑、回复药 G 消耗和回复、古老秘药恢复体力和耐力。移动端及联机待测。[MHGU Recomp](https://github.com/morerokk/MHGURecomp) · [崛起风格盾斧](https://github.com/Akumi-xu/MHGU-Rise-Style-Charge-Blade)

## English

Use medicine from GU's native item bar and move the left stick to walk. Hold sprint to run or release it to continue drinking while walking. Potions and Mega Potions restore health in stages. An Ancient Potion consumes one item and restores health and stamina.

Download and build the source below. Close the game and place the generated build/romfs under MHGURecomp/mods/Rise Mobile Medicine/. When upgrading from the previous standalone wheel mod, remove its mod folder first. To uninstall, close the game and remove this mod's folder. [Download source](https://github.com/Akumi-xu/MHGU-Rise-Mobile-Medicine/archive/refs/tags/v2.0.0-Recomp.zip) · [Release notes](https://github.com/Akumi-xu/MHGU-Rise-Mobile-Medicine/releases/tag/v2.0.0-Recomp)

The build needs your own Nintendo Switch Monster Hunter Rise: Sunbreak romfs dump, Python 3.10 or newer, zstandard 0.25.0 from requirements.txt, and the ARM32 cross-compiler arm-none-eabi-gcc. Verified with Python 3.13 and xPack GCC 15.2.1. The builder reads motion data from the patch_001 and patch_011 PAKs. The generated NRO and game assets stay on your machine. [xPack GCC setup](https://xpack-dev-tools.github.io/arm-none-eabi-gcc-xpack/docs/install/)

~~~powershell
# Set ARM_CC if the compiler is not on PATH
$env:ARM_CC = 'C:\toolchain\bin\arm-none-eabi-gcc.exe'
python build.py --sunbreak-romfs 'D:\your-sunbreak-dump\romfs'
~~~

Tested in quest 30237 on Windows Recomp 0.21.2 with Forge 2.0.0, using a copy of a save. Both the stock Charge Blade and the shared-R build of Rise-Style Charge Blade were tested. The checks covered the walk-to-sprint transition, Mega Potion consumption and healing, and Ancient Potion health and stamina restoration. Mobile Recomp and multiplayer are untested. [MHGU Recomp](https://github.com/morerokk/MHGURecomp) · [Rise-Style Charge Blade](https://github.com/Akumi-xu/MHGU-Rise-Style-Charge-Blade)

## 致谢 / Credits

- Akumi-xu · MOD 制作与实测 / Mod development and playtesting
- 使用 OpenAI Codex 协助开发 / Developed with assistance from OpenAI Codex
- RE Engine 动作格式参考 / RE Engine motion-format reference. [RevilLib](https://github.com/PredatorCZ/RevilLib/tree/e17f9718ea571f040a7e1f331c28a4d45a6066b5)
- 游戏与动作素材归 Capcom 所有 / Game and animation assets belong to Capcom.
