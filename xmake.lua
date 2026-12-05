set_project("GD32_FFTFilter")
set_xmakever("2.8.0")

set_allowedplats("cross")
set_defaultplat("cross")
set_defaultarchs("cortex-m4")
set_defaultmode("release")
add_rules("mode.debug", "mode.release")

option("arm_llvm")
    set_default("E:/Tools/ARM_LLVM")
    set_showmenu(true)
option_end()

toolchain("arm-clang")
    set_kind("standalone")
    on_check(function (toolchain)
        local sdk = get_config("arm_llvm") or "E:/Tools/ARM_LLVM"
        return os.isfile(path.join(sdk, "bin", "clang.exe"))
    end)
    on_load(function (toolchain)
        local bin = path.join(get_config("arm_llvm") or "E:/Tools/ARM_LLVM", "bin")
        toolchain:set("toolset", "cc",    path.join(bin, "clang.exe"))
        toolchain:set("toolset", "as",    path.join(bin, "clang.exe"))
        toolchain:set("toolset", "ld",    path.join(bin, "clang.exe"))
        toolchain:set("toolset", "ar",    path.join(bin, "llvm-ar.exe"))
        toolchain:set("toolset", "strip", path.join(bin, "llvm-strip.exe"))

        local mcu = {
            "--target=arm-none-eabi",
            "-mcpu=cortex-m4",
            "-mthumb",
            "-mfpu=fpv4-sp-d16",
            "-mfloat-abi=hard"
        }
        toolchain:add("cxflags", mcu, "-ffunction-sections", "-fdata-sections", "-fno-common")
        toolchain:add("asflags", mcu, "-x", "assembler-with-cpp")
        toolchain:add("ldflags", mcu, "-nostartfiles", "-Wl,--gc-sections")
    end)
toolchain_end()

set_toolchains("arm-clang")
set_languages("c11")
set_policy("check.auto_ignore_flags", false)

target("GD32_FFTFilter")
    set_kind("binary")
    set_filename("GD32_FFTFilter.elf")
    set_strip("none")
    set_targetdir("$(projectdir)/build")
    set_objectdir(path.join(os.tmpdir(), "gd32_fftfilter_objs"))
    set_dependir(path.join(os.tmpdir(), "gd32_fftfilter_deps"))

    add_defines("GD32F470", "USE_STDPERIPH_DRIVER", "HXTAL_VALUE=25000000U")
    if is_mode("debug") then
        set_optimize("none")
        add_cxflags("-Og", "-g3", {force = true})
    else
        set_optimize("faster")
        add_cxflags("-O2", "-g", {force = true})
    end

    add_includedirs(
        "CMSIS",
        "CMSIS/GD/GD32F4xx/Include",
        "GD32F4xx_standard_peripheral/Include",
        "ARM_DSP/Include",
        "ARM_DSP/PrivateInclude",
        "User"
    )

    -- 第三方库源码（屏蔽库自身告警，仅编译实际需要的浮点 DSP 模块）
    add_files(
        "CMSIS/GD/GD32F4xx/Source/system_gd32f4xx.c",
        "GD32F4xx_standard_peripheral/Source/gd32f4xx_rcu.c",
        "GD32F4xx_standard_peripheral/Source/gd32f4xx_gpio.c",
        "GD32F4xx_standard_peripheral/Source/gd32f4xx_misc.c",
        "GD32F4xx_standard_peripheral/Source/gd32f4xx_adc.c",
        "GD32F4xx_standard_peripheral/Source/gd32f4xx_dac.c",
        "GD32F4xx_standard_peripheral/Source/gd32f4xx_dma.c",
        "GD32F4xx_standard_peripheral/Source/gd32f4xx_timer.c",
        "GD32F4xx_standard_peripheral/Source/gd32f4xx_usart.c",
        "ARM_DSP/Source/CommonTables/CommonTables.c",
        "ARM_DSP/Source/TransformFunctions/TransformFunctions.c",
        {cxflags = "-w"}
    )

    -- 应用与启动代码
    add_files("User/*.c", "startup_gd32f450_470.S", {cxflags = {"-Wall", "-Wextra", "-Wno-unused-parameter"}})
    add_syslinks("m")

    on_load(function (target)
        local ldscript = path.join(os.projectdir(), "gd32f470xE_flash.ld")
        target:add("ldflags", "-T" .. ldscript, {force = true})
        target:add("dependfiles", ldscript)
    end)

    after_build(function (target)
        local out = target:targetdir()
        os.tryrm(target:objectdir())
        os.tryrm(target:dependir())
        os.tryrm(path.join(out, ".objs"))
        os.tryrm(path.join(out, ".deps"))
        os.tryrm(path.join(out, ".build_cache"))
        for _, f in ipairs(os.files(path.join(out, "*"))) do
            if path.filename(f) ~= "GD32_FFTFilter.elf" then
                os.tryrm(f)
            end
        end
        for _, d in ipairs(os.dirs(path.join(out, "*"))) do
            os.tryrm(d)
        end
        local size = path.join(get_config("arm_llvm") or "E:/Tools/ARM_LLVM", "bin", "llvm-size.exe")
        if os.isfile(size) then
            os.execv(size, {target:targetfile()})
        end
    end)
target_end()
