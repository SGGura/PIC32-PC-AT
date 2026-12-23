#
# Generated Makefile - do not edit!
#
# Edit the Makefile in the project folder instead (../Makefile). Each target
# has a -pre and a -post target defined where you can add customized code.
#
# This makefile implements configuration specific macros and targets.


# Include project Makefile
ifeq "${IGNORE_LOCAL}" "TRUE"
# do not include local makefile. User is passing all local related variables already
else
include Makefile
# Include makefile containing local settings
ifeq "$(wildcard nbproject/Makefile-local-Testing.mk)" "nbproject/Makefile-local-Testing.mk"
include nbproject/Makefile-local-Testing.mk
endif
endif

# Environment
MKDIR=gnumkdir -p
RM=rm -f 
MV=mv 
CP=cp 

# Macros
CND_CONF=Testing
ifeq ($(TYPE_IMAGE), DEBUG_RUN)
IMAGE_TYPE=debug
OUTPUT_SUFFIX=elf
DEBUGGABLE_SUFFIX=elf
FINAL_IMAGE=${DISTDIR}/PC_AT.X.${IMAGE_TYPE}.${OUTPUT_SUFFIX}
else
IMAGE_TYPE=production
OUTPUT_SUFFIX=hex
DEBUGGABLE_SUFFIX=elf
FINAL_IMAGE=${DISTDIR}/PC_AT.X.${IMAGE_TYPE}.${OUTPUT_SUFFIX}
endif

ifeq ($(COMPARE_BUILD), true)
COMPARISON_BUILD=-mafrlcsj
else
COMPARISON_BUILD=
endif

# Object Directory
OBJECTDIR=build/${CND_CONF}/${IMAGE_TYPE}

# Distribution Directory
DISTDIR=dist/${CND_CONF}/${IMAGE_TYPE}

# Source Files Quoted if spaced
SOURCEFILES_QUOTED_IF_SPACED=Source/286/i286.c Source/286/i286_pm.c Source/AT/pc_at.c Source/AT/cga.c Source/AT/ega.c Source/AT/mouse.c Source/AT/sblaster.c Source/AT/opl2.c Source/AT/bios_hle.c Source/AT/disk_at.c Source/AT/ems.c Source/EBI/EBI.c Source/fatfs/fatFS_Service.c Source/fatfs/ff.c Source/fatfs/ffsystem.c Source/fatfs/ffunicode.c Source/fatfs/mmcPIC32.c Source/Graphics/KD035HVFBA062.c Source/Graphics/Arial_Narow_21.c Source/Graphics/Primitive.c Source/PSRAM/aps6404l.c Source/Config_Bits.c Source/UART.c Source/Board.c Source/KeyBoard.c Source/Sound.c Source/PC_AT.c Source/Timer_Tact_286.c Source/Timer.c Source/Touch/TouchScreen.c Source/Touch/Touch_I2C.c

# Object Files Quoted if spaced
OBJECTFILES_QUOTED_IF_SPACED=${OBJECTDIR}/Source/286/i286.o ${OBJECTDIR}/Source/286/i286_pm.o ${OBJECTDIR}/Source/AT/pc_at.o ${OBJECTDIR}/Source/AT/cga.o ${OBJECTDIR}/Source/AT/ega.o ${OBJECTDIR}/Source/AT/mouse.o ${OBJECTDIR}/Source/AT/sblaster.o ${OBJECTDIR}/Source/AT/opl2.o ${OBJECTDIR}/Source/AT/bios_hle.o ${OBJECTDIR}/Source/AT/disk_at.o ${OBJECTDIR}/Source/AT/ems.o ${OBJECTDIR}/Source/EBI/EBI.o ${OBJECTDIR}/Source/fatfs/fatFS_Service.o ${OBJECTDIR}/Source/fatfs/ff.o ${OBJECTDIR}/Source/fatfs/ffsystem.o ${OBJECTDIR}/Source/fatfs/ffunicode.o ${OBJECTDIR}/Source/fatfs/mmcPIC32.o ${OBJECTDIR}/Source/Graphics/KD035HVFBA062.o ${OBJECTDIR}/Source/Graphics/Arial_Narow_21.o ${OBJECTDIR}/Source/Graphics/Primitive.o ${OBJECTDIR}/Source/PSRAM/aps6404l.o ${OBJECTDIR}/Source/Config_Bits.o ${OBJECTDIR}/Source/UART.o ${OBJECTDIR}/Source/Board.o ${OBJECTDIR}/Source/KeyBoard.o ${OBJECTDIR}/Source/Sound.o ${OBJECTDIR}/Source/PC_AT.o ${OBJECTDIR}/Source/Timer_Tact_286.o ${OBJECTDIR}/Source/Timer.o ${OBJECTDIR}/Source/Touch/TouchScreen.o ${OBJECTDIR}/Source/Touch/Touch_I2C.o
POSSIBLE_DEPFILES=${OBJECTDIR}/Source/286/i286.o.d ${OBJECTDIR}/Source/286/i286_pm.o.d ${OBJECTDIR}/Source/AT/pc_at.o.d ${OBJECTDIR}/Source/AT/cga.o.d ${OBJECTDIR}/Source/AT/ega.o.d ${OBJECTDIR}/Source/AT/mouse.o.d ${OBJECTDIR}/Source/AT/sblaster.o.d ${OBJECTDIR}/Source/AT/opl2.o.d ${OBJECTDIR}/Source/AT/bios_hle.o.d ${OBJECTDIR}/Source/AT/disk_at.o.d ${OBJECTDIR}/Source/AT/ems.o.d ${OBJECTDIR}/Source/EBI/EBI.o.d ${OBJECTDIR}/Source/fatfs/fatFS_Service.o.d ${OBJECTDIR}/Source/fatfs/ff.o.d ${OBJECTDIR}/Source/fatfs/ffsystem.o.d ${OBJECTDIR}/Source/fatfs/ffunicode.o.d ${OBJECTDIR}/Source/fatfs/mmcPIC32.o.d ${OBJECTDIR}/Source/Graphics/KD035HVFBA062.o.d ${OBJECTDIR}/Source/Graphics/Arial_Narow_21.o.d ${OBJECTDIR}/Source/Graphics/Primitive.o.d ${OBJECTDIR}/Source/PSRAM/aps6404l.o.d ${OBJECTDIR}/Source/Config_Bits.o.d ${OBJECTDIR}/Source/UART.o.d ${OBJECTDIR}/Source/Board.o.d ${OBJECTDIR}/Source/KeyBoard.o.d ${OBJECTDIR}/Source/Sound.o.d ${OBJECTDIR}/Source/PC_AT.o.d ${OBJECTDIR}/Source/Timer_Tact_286.o.d ${OBJECTDIR}/Source/Timer.o.d ${OBJECTDIR}/Source/Touch/TouchScreen.o.d ${OBJECTDIR}/Source/Touch/Touch_I2C.o.d

# Object Files
OBJECTFILES=${OBJECTDIR}/Source/286/i286.o ${OBJECTDIR}/Source/286/i286_pm.o ${OBJECTDIR}/Source/AT/pc_at.o ${OBJECTDIR}/Source/AT/cga.o ${OBJECTDIR}/Source/AT/ega.o ${OBJECTDIR}/Source/AT/mouse.o ${OBJECTDIR}/Source/AT/sblaster.o ${OBJECTDIR}/Source/AT/opl2.o ${OBJECTDIR}/Source/AT/bios_hle.o ${OBJECTDIR}/Source/AT/disk_at.o ${OBJECTDIR}/Source/AT/ems.o ${OBJECTDIR}/Source/EBI/EBI.o ${OBJECTDIR}/Source/fatfs/fatFS_Service.o ${OBJECTDIR}/Source/fatfs/ff.o ${OBJECTDIR}/Source/fatfs/ffsystem.o ${OBJECTDIR}/Source/fatfs/ffunicode.o ${OBJECTDIR}/Source/fatfs/mmcPIC32.o ${OBJECTDIR}/Source/Graphics/KD035HVFBA062.o ${OBJECTDIR}/Source/Graphics/Arial_Narow_21.o ${OBJECTDIR}/Source/Graphics/Primitive.o ${OBJECTDIR}/Source/PSRAM/aps6404l.o ${OBJECTDIR}/Source/Config_Bits.o ${OBJECTDIR}/Source/UART.o ${OBJECTDIR}/Source/Board.o ${OBJECTDIR}/Source/KeyBoard.o ${OBJECTDIR}/Source/Sound.o ${OBJECTDIR}/Source/PC_AT.o ${OBJECTDIR}/Source/Timer_Tact_286.o ${OBJECTDIR}/Source/Timer.o ${OBJECTDIR}/Source/Touch/TouchScreen.o ${OBJECTDIR}/Source/Touch/Touch_I2C.o

# Source Files
SOURCEFILES=Source/286/i286.c Source/286/i286_pm.c Source/AT/pc_at.c Source/AT/cga.c Source/AT/ega.c Source/AT/mouse.c Source/AT/sblaster.c Source/AT/opl2.c Source/AT/bios_hle.c Source/AT/disk_at.c Source/AT/ems.c Source/EBI/EBI.c Source/fatfs/fatFS_Service.c Source/fatfs/ff.c Source/fatfs/ffsystem.c Source/fatfs/ffunicode.c Source/fatfs/mmcPIC32.c Source/Graphics/KD035HVFBA062.c Source/Graphics/Arial_Narow_21.c Source/Graphics/Primitive.c Source/PSRAM/aps6404l.c Source/Config_Bits.c Source/UART.c Source/Board.c Source/KeyBoard.c Source/Sound.c Source/PC_AT.c Source/Timer_Tact_286.c Source/Timer.c Source/Touch/TouchScreen.c Source/Touch/Touch_I2C.c



CFLAGS=
ASFLAGS=
LDLIBSOPTIONS=

############# Tool locations ##########################################
# If you copy a project from one host to another, the path where the  #
# compiler is installed may be different.                             #
# If you open this project with MPLAB X in the new host, this         #
# makefile will be regenerated and the paths will be corrected.       #
#######################################################################
# fixDeps replaces a bunch of sed/cat/printf statements that slow down the build
FIXDEPS=fixDeps

.build-conf:  ${BUILD_SUBPROJECTS}
ifneq ($(INFORMATION_MESSAGE), )
	@echo $(INFORMATION_MESSAGE)
endif
	${MAKE}  -f nbproject/Makefile-Testing.mk ${DISTDIR}/PC_AT.X.${IMAGE_TYPE}.${OUTPUT_SUFFIX}

MP_PROCESSOR_OPTION=32MZ2048EFH100
MP_LINKER_FILE_OPTION=
# ------------------------------------------------------------------------------------
# Rules for buildStep: assemble
ifeq ($(TYPE_IMAGE), DEBUG_RUN)
else
endif

# ------------------------------------------------------------------------------------
# Rules for buildStep: assembleWithPreprocess
ifeq ($(TYPE_IMAGE), DEBUG_RUN)
else
endif

# ------------------------------------------------------------------------------------
# Rules for buildStep: compile
ifeq ($(TYPE_IMAGE), DEBUG_RUN)
${OBJECTDIR}/Source/286/i286.o: Source/286/i286.c  .generated_files/flags/Testing/835eb4131193e543b175577a127727f10f68f13d .generated_files/flags/Testing/da39a3ee5e6b4b0d3255bfef95601890afd80709
	@${MKDIR} "${OBJECTDIR}/Source/286" 
	@${RM} ${OBJECTDIR}/Source/286/i286.o.d 
	@${RM} ${OBJECTDIR}/Source/286/i286.o 
	${MP_CC}  $(MP_EXTRA_CC_PRE) -g -D__DEBUG   -fframe-base-loclist  -x c -c -mprocessor=$(MP_PROCESSOR_OPTION)  -O3 -funroll-loops -fomit-frame-pointer -fno-common -I"Source" -I"Source/Graphics" -I"Source/AT" -I"Source/286" -I"Source/PSRAM" -I"Source/EBI" -I"Source/Touch" -I"Source/fatfs" -MP -MMD -MF "${OBJECTDIR}/Source/286/i286.o.d" -o ${OBJECTDIR}/Source/286/i286.o Source/286/i286.c    -DXPRJ_Testing=$(CND_CONF)    $(COMPARISON_BUILD)  -DTESTING  -mdfp="${DFP_DIR}"  
	
${OBJECTDIR}/Source/286/i286_pm.o: Source/286/i286_pm.c  .generated_files/flags/Testing/7b52ab2887cc50451e39e0e1bef67d63798b0c68 .generated_files/flags/Testing/da39a3ee5e6b4b0d3255bfef95601890afd80709
	@${MKDIR} "${OBJECTDIR}/Source/286" 
	@${RM} ${OBJECTDIR}/Source/286/i286_pm.o.d 
	@${RM} ${OBJECTDIR}/Source/286/i286_pm.o 
	${MP_CC}  $(MP_EXTRA_CC_PRE) -g -D__DEBUG   -fframe-base-loclist  -x c -c -mprocessor=$(MP_PROCESSOR_OPTION)  -O3 -funroll-loops -fomit-frame-pointer -fno-common -I"Source" -I"Source/Graphics" -I"Source/AT" -I"Source/286" -I"Source/PSRAM" -I"Source/EBI" -I"Source/Touch" -I"Source/fatfs" -MP -MMD -MF "${OBJECTDIR}/Source/286/i286_pm.o.d" -o ${OBJECTDIR}/Source/286/i286_pm.o Source/286/i286_pm.c    -DXPRJ_Testing=$(CND_CONF)    $(COMPARISON_BUILD)  -DTESTING  -mdfp="${DFP_DIR}"  
	
${OBJECTDIR}/Source/AT/pc_at.o: Source/AT/pc_at.c  .generated_files/flags/Testing/205767411e40115774a5ebe4911b47419d78e2e .generated_files/flags/Testing/da39a3ee5e6b4b0d3255bfef95601890afd80709
	@${MKDIR} "${OBJECTDIR}/Source/AT" 
	@${RM} ${OBJECTDIR}/Source/AT/pc_at.o.d 
	@${RM} ${OBJECTDIR}/Source/AT/pc_at.o 
	${MP_CC}  $(MP_EXTRA_CC_PRE) -g -D__DEBUG   -fframe-base-loclist  -x c -c -mprocessor=$(MP_PROCESSOR_OPTION)  -O3 -funroll-loops -fomit-frame-pointer -fno-common -I"Source" -I"Source/Graphics" -I"Source/AT" -I"Source/286" -I"Source/PSRAM" -I"Source/EBI" -I"Source/Touch" -I"Source/fatfs" -MP -MMD -MF "${OBJECTDIR}/Source/AT/pc_at.o.d" -o ${OBJECTDIR}/Source/AT/pc_at.o Source/AT/pc_at.c    -DXPRJ_Testing=$(CND_CONF)    $(COMPARISON_BUILD)  -DTESTING  -mdfp="${DFP_DIR}"  
	
${OBJECTDIR}/Source/AT/cga.o: Source/AT/cga.c  .generated_files/flags/Testing/86e298465f6d3d4a38c16378ba08b5b6e52f24cb .generated_files/flags/Testing/da39a3ee5e6b4b0d3255bfef95601890afd80709
	@${MKDIR} "${OBJECTDIR}/Source/AT" 
	@${RM} ${OBJECTDIR}/Source/AT/cga.o.d 
	@${RM} ${OBJECTDIR}/Source/AT/cga.o 
	${MP_CC}  $(MP_EXTRA_CC_PRE) -g -D__DEBUG   -fframe-base-loclist  -x c -c -mprocessor=$(MP_PROCESSOR_OPTION)  -O3 -funroll-loops -fomit-frame-pointer -fno-common -I"Source" -I"Source/Graphics" -I"Source/AT" -I"Source/286" -I"Source/PSRAM" -I"Source/EBI" -I"Source/Touch" -I"Source/fatfs" -MP -MMD -MF "${OBJECTDIR}/Source/AT/cga.o.d" -o ${OBJECTDIR}/Source/AT/cga.o Source/AT/cga.c    -DXPRJ_Testing=$(CND_CONF)    $(COMPARISON_BUILD)  -DTESTING  -mdfp="${DFP_DIR}"  
	
${OBJECTDIR}/Source/AT/ega.o: Source/AT/ega.c  .generated_files/flags/Testing/7c74b5738afdb2cb34dd3436bfd57d69b70b06a3 .generated_files/flags/Testing/da39a3ee5e6b4b0d3255bfef95601890afd80709
	@${MKDIR} "${OBJECTDIR}/Source/AT" 
	@${RM} ${OBJECTDIR}/Source/AT/ega.o.d 
	@${RM} ${OBJECTDIR}/Source/AT/ega.o 
	${MP_CC}  $(MP_EXTRA_CC_PRE) -g -D__DEBUG   -fframe-base-loclist  -x c -c -mprocessor=$(MP_PROCESSOR_OPTION)  -O3 -funroll-loops -fomit-frame-pointer -fno-common -I"Source" -I"Source/Graphics" -I"Source/AT" -I"Source/286" -I"Source/PSRAM" -I"Source/EBI" -I"Source/Touch" -I"Source/fatfs" -MP -MMD -MF "${OBJECTDIR}/Source/AT/ega.o.d" -o ${OBJECTDIR}/Source/AT/ega.o Source/AT/ega.c    -DXPRJ_Testing=$(CND_CONF)    $(COMPARISON_BUILD)  -DTESTING  -mdfp="${DFP_DIR}"  
	
${OBJECTDIR}/Source/AT/mouse.o: Source/AT/mouse.c  .generated_files/flags/Testing/a119bda5374118c44860717016890dc93ccd06f .generated_files/flags/Testing/da39a3ee5e6b4b0d3255bfef95601890afd80709
	@${MKDIR} "${OBJECTDIR}/Source/AT" 
	@${RM} ${OBJECTDIR}/Source/AT/mouse.o.d 
	@${RM} ${OBJECTDIR}/Source/AT/mouse.o 
	${MP_CC}  $(MP_EXTRA_CC_PRE) -g -D__DEBUG   -fframe-base-loclist  -x c -c -mprocessor=$(MP_PROCESSOR_OPTION)  -O3 -funroll-loops -fomit-frame-pointer -fno-common -I"Source" -I"Source/Graphics" -I"Source/AT" -I"Source/286" -I"Source/PSRAM" -I"Source/EBI" -I"Source/Touch" -I"Source/fatfs" -MP -MMD -MF "${OBJECTDIR}/Source/AT/mouse.o.d" -o ${OBJECTDIR}/Source/AT/mouse.o Source/AT/mouse.c    -DXPRJ_Testing=$(CND_CONF)    $(COMPARISON_BUILD)  -DTESTING  -mdfp="${DFP_DIR}"  
${OBJECTDIR}/Source/AT/sblaster.o: Source/AT/sblaster.c  .generated_files/flags/Testing/a119bda5374118c44860717016890dc93ccd06f .generated_files/flags/Testing/da39a3ee5e6b4b0d3255bfef95601890afd80709
	@${MKDIR} "${OBJECTDIR}/Source/AT" 
	@${RM} ${OBJECTDIR}/Source/AT/sblaster.o.d 
	@${RM} ${OBJECTDIR}/Source/AT/sblaster.o 
	${MP_CC}  $(MP_EXTRA_CC_PRE) -g -D__DEBUG   -fframe-base-loclist  -x c -c -mprocessor=$(MP_PROCESSOR_OPTION)  -O3 -funroll-loops -fomit-frame-pointer -fno-common -I"Source" -I"Source/Graphics" -I"Source/AT" -I"Source/286" -I"Source/PSRAM" -I"Source/EBI" -I"Source/Touch" -I"Source/fatfs" -MP -MMD -MF "${OBJECTDIR}/Source/AT/sblaster.o.d" -o ${OBJECTDIR}/Source/AT/sblaster.o Source/AT/sblaster.c    -DXPRJ_Testing=$(CND_CONF)    $(COMPARISON_BUILD)  -DTESTING  -mdfp="${DFP_DIR}"  
${OBJECTDIR}/Source/AT/opl2.o: Source/AT/opl2.c  .generated_files/flags/Testing/a119bda5374118c44860717016890dc93ccd06f .generated_files/flags/Testing/da39a3ee5e6b4b0d3255bfef95601890afd80709
	@${MKDIR} "${OBJECTDIR}/Source/AT" 
	@${RM} ${OBJECTDIR}/Source/AT/opl2.o.d 
	@${RM} ${OBJECTDIR}/Source/AT/opl2.o 
	${MP_CC}  $(MP_EXTRA_CC_PRE) -g -D__DEBUG   -fframe-base-loclist  -x c -c -mprocessor=$(MP_PROCESSOR_OPTION)  -O3 -funroll-loops -fomit-frame-pointer -fno-common -I"Source" -I"Source/Graphics" -I"Source/AT" -I"Source/286" -I"Source/PSRAM" -I"Source/EBI" -I"Source/Touch" -I"Source/fatfs" -MP -MMD -MF "${OBJECTDIR}/Source/AT/opl2.o.d" -o ${OBJECTDIR}/Source/AT/opl2.o Source/AT/opl2.c    -DXPRJ_Testing=$(CND_CONF)    $(COMPARISON_BUILD)  -DTESTING  -mdfp="${DFP_DIR}"  
	
${OBJECTDIR}/Source/AT/bios_hle.o: Source/AT/bios_hle.c  .generated_files/flags/Testing/b7fcaddab4c41e05bd976ba42eec273a081170 .generated_files/flags/Testing/da39a3ee5e6b4b0d3255bfef95601890afd80709
	@${MKDIR} "${OBJECTDIR}/Source/AT" 
	@${RM} ${OBJECTDIR}/Source/AT/bios_hle.o.d 
	@${RM} ${OBJECTDIR}/Source/AT/bios_hle.o 
	${MP_CC}  $(MP_EXTRA_CC_PRE) -g -D__DEBUG   -fframe-base-loclist  -x c -c -mprocessor=$(MP_PROCESSOR_OPTION)  -O3 -funroll-loops -fomit-frame-pointer -fno-common -I"Source" -I"Source/Graphics" -I"Source/AT" -I"Source/286" -I"Source/PSRAM" -I"Source/EBI" -I"Source/Touch" -I"Source/fatfs" -MP -MMD -MF "${OBJECTDIR}/Source/AT/bios_hle.o.d" -o ${OBJECTDIR}/Source/AT/bios_hle.o Source/AT/bios_hle.c    -DXPRJ_Testing=$(CND_CONF)    $(COMPARISON_BUILD)  -DTESTING  -mdfp="${DFP_DIR}"  
	
${OBJECTDIR}/Source/AT/disk_at.o: Source/AT/disk_at.c  .generated_files/flags/Testing/61547315bc043a372efcebec1118ecc349c36633 .generated_files/flags/Testing/da39a3ee5e6b4b0d3255bfef95601890afd80709
	@${MKDIR} "${OBJECTDIR}/Source/AT" 
	@${RM} ${OBJECTDIR}/Source/AT/disk_at.o.d 
	@${RM} ${OBJECTDIR}/Source/AT/disk_at.o 
	${MP_CC}  $(MP_EXTRA_CC_PRE) -g -D__DEBUG   -fframe-base-loclist  -x c -c -mprocessor=$(MP_PROCESSOR_OPTION)  -O3 -funroll-loops -fomit-frame-pointer -fno-common -I"Source" -I"Source/Graphics" -I"Source/AT" -I"Source/286" -I"Source/PSRAM" -I"Source/EBI" -I"Source/Touch" -I"Source/fatfs" -MP -MMD -MF "${OBJECTDIR}/Source/AT/disk_at.o.d" -o ${OBJECTDIR}/Source/AT/disk_at.o Source/AT/disk_at.c    -DXPRJ_Testing=$(CND_CONF)    $(COMPARISON_BUILD)  -DTESTING  -mdfp="${DFP_DIR}"  
	
${OBJECTDIR}/Source/AT/ems.o: Source/AT/ems.c  .generated_files/flags/Testing/16ba1a68eff841122e4410301bb8ef513b3457d2 .generated_files/flags/Testing/da39a3ee5e6b4b0d3255bfef95601890afd80709
	@${MKDIR} "${OBJECTDIR}/Source/AT" 
	@${RM} ${OBJECTDIR}/Source/AT/ems.o.d 
	@${RM} ${OBJECTDIR}/Source/AT/ems.o 
	${MP_CC}  $(MP_EXTRA_CC_PRE) -g -D__DEBUG   -fframe-base-loclist  -x c -c -mprocessor=$(MP_PROCESSOR_OPTION)  -O3 -funroll-loops -fomit-frame-pointer -fno-common -I"Source" -I"Source/Graphics" -I"Source/AT" -I"Source/286" -I"Source/PSRAM" -I"Source/EBI" -I"Source/Touch" -I"Source/fatfs" -MP -MMD -MF "${OBJECTDIR}/Source/AT/ems.o.d" -o ${OBJECTDIR}/Source/AT/ems.o Source/AT/ems.c    -DXPRJ_Testing=$(CND_CONF)    $(COMPARISON_BUILD)  -DTESTING  -mdfp="${DFP_DIR}"  
	
${OBJECTDIR}/Source/EBI/EBI.o: Source/EBI/EBI.c  .generated_files/flags/Testing/f072a41ebaa9c9d87bcf0cbaf1524c3207717af4 .generated_files/flags/Testing/da39a3ee5e6b4b0d3255bfef95601890afd80709
	@${MKDIR} "${OBJECTDIR}/Source/EBI" 
	@${RM} ${OBJECTDIR}/Source/EBI/EBI.o.d 
	@${RM} ${OBJECTDIR}/Source/EBI/EBI.o 
	${MP_CC}  $(MP_EXTRA_CC_PRE) -g -D__DEBUG   -fframe-base-loclist  -x c -c -mprocessor=$(MP_PROCESSOR_OPTION)  -O3 -funroll-loops -fomit-frame-pointer -fno-common -I"Source" -I"Source/Graphics" -I"Source/AT" -I"Source/286" -I"Source/PSRAM" -I"Source/EBI" -I"Source/Touch" -I"Source/fatfs" -MP -MMD -MF "${OBJECTDIR}/Source/EBI/EBI.o.d" -o ${OBJECTDIR}/Source/EBI/EBI.o Source/EBI/EBI.c    -DXPRJ_Testing=$(CND_CONF)    $(COMPARISON_BUILD)  -DTESTING  -mdfp="${DFP_DIR}"  
	
${OBJECTDIR}/Source/fatfs/fatFS_Service.o: Source/fatfs/fatFS_Service.c  .generated_files/flags/Testing/d886f3757bd1b898fcd2c9d70c7a580c41e95823 .generated_files/flags/Testing/da39a3ee5e6b4b0d3255bfef95601890afd80709
	@${MKDIR} "${OBJECTDIR}/Source/fatfs" 
	@${RM} ${OBJECTDIR}/Source/fatfs/fatFS_Service.o.d 
	@${RM} ${OBJECTDIR}/Source/fatfs/fatFS_Service.o 
	${MP_CC}  $(MP_EXTRA_CC_PRE) -g -D__DEBUG   -fframe-base-loclist  -x c -c -mprocessor=$(MP_PROCESSOR_OPTION)  -O3 -funroll-loops -fomit-frame-pointer -fno-common -I"Source" -I"Source/Graphics" -I"Source/AT" -I"Source/286" -I"Source/PSRAM" -I"Source/EBI" -I"Source/Touch" -I"Source/fatfs" -MP -MMD -MF "${OBJECTDIR}/Source/fatfs/fatFS_Service.o.d" -o ${OBJECTDIR}/Source/fatfs/fatFS_Service.o Source/fatfs/fatFS_Service.c    -DXPRJ_Testing=$(CND_CONF)    $(COMPARISON_BUILD)  -DTESTING  -mdfp="${DFP_DIR}"  
	
${OBJECTDIR}/Source/fatfs/ff.o: Source/fatfs/ff.c  .generated_files/flags/Testing/6684b6adadde9d56b1262ba7105aae7c0dabe4e2 .generated_files/flags/Testing/da39a3ee5e6b4b0d3255bfef95601890afd80709
	@${MKDIR} "${OBJECTDIR}/Source/fatfs" 
	@${RM} ${OBJECTDIR}/Source/fatfs/ff.o.d 
	@${RM} ${OBJECTDIR}/Source/fatfs/ff.o 
	${MP_CC}  $(MP_EXTRA_CC_PRE) -g -D__DEBUG   -fframe-base-loclist  -x c -c -mprocessor=$(MP_PROCESSOR_OPTION)  -O3 -funroll-loops -fomit-frame-pointer -fno-common -I"Source" -I"Source/Graphics" -I"Source/AT" -I"Source/286" -I"Source/PSRAM" -I"Source/EBI" -I"Source/Touch" -I"Source/fatfs" -MP -MMD -MF "${OBJECTDIR}/Source/fatfs/ff.o.d" -o ${OBJECTDIR}/Source/fatfs/ff.o Source/fatfs/ff.c    -DXPRJ_Testing=$(CND_CONF)    $(COMPARISON_BUILD)  -DTESTING  -mdfp="${DFP_DIR}"  
	
${OBJECTDIR}/Source/fatfs/ffsystem.o: Source/fatfs/ffsystem.c  .generated_files/flags/Testing/ea2d580da22ee3c2cf9982f1728c45eb5148ec58 .generated_files/flags/Testing/da39a3ee5e6b4b0d3255bfef95601890afd80709
	@${MKDIR} "${OBJECTDIR}/Source/fatfs" 
	@${RM} ${OBJECTDIR}/Source/fatfs/ffsystem.o.d 
	@${RM} ${OBJECTDIR}/Source/fatfs/ffsystem.o 
	${MP_CC}  $(MP_EXTRA_CC_PRE) -g -D__DEBUG   -fframe-base-loclist  -x c -c -mprocessor=$(MP_PROCESSOR_OPTION)  -O3 -funroll-loops -fomit-frame-pointer -fno-common -I"Source" -I"Source/Graphics" -I"Source/AT" -I"Source/286" -I"Source/PSRAM" -I"Source/EBI" -I"Source/Touch" -I"Source/fatfs" -MP -MMD -MF "${OBJECTDIR}/Source/fatfs/ffsystem.o.d" -o ${OBJECTDIR}/Source/fatfs/ffsystem.o Source/fatfs/ffsystem.c    -DXPRJ_Testing=$(CND_CONF)    $(COMPARISON_BUILD)  -DTESTING  -mdfp="${DFP_DIR}"  
	
${OBJECTDIR}/Source/fatfs/ffunicode.o: Source/fatfs/ffunicode.c  .generated_files/flags/Testing/2c1377d1388af929c327483088c4a38fcd97540a .generated_files/flags/Testing/da39a3ee5e6b4b0d3255bfef95601890afd80709
	@${MKDIR} "${OBJECTDIR}/Source/fatfs" 
	@${RM} ${OBJECTDIR}/Source/fatfs/ffunicode.o.d 
	@${RM} ${OBJECTDIR}/Source/fatfs/ffunicode.o 
	${MP_CC}  $(MP_EXTRA_CC_PRE) -g -D__DEBUG   -fframe-base-loclist  -x c -c -mprocessor=$(MP_PROCESSOR_OPTION)  -O3 -funroll-loops -fomit-frame-pointer -fno-common -I"Source" -I"Source/Graphics" -I"Source/AT" -I"Source/286" -I"Source/PSRAM" -I"Source/EBI" -I"Source/Touch" -I"Source/fatfs" -MP -MMD -MF "${OBJECTDIR}/Source/fatfs/ffunicode.o.d" -o ${OBJECTDIR}/Source/fatfs/ffunicode.o Source/fatfs/ffunicode.c    -DXPRJ_Testing=$(CND_CONF)    $(COMPARISON_BUILD)  -DTESTING  -mdfp="${DFP_DIR}"  
	
${OBJECTDIR}/Source/fatfs/mmcPIC32.o: Source/fatfs/mmcPIC32.c  .generated_files/flags/Testing/4aa1d61a6438e7f72b7e1b8a49f8aa88b3c1e00b .generated_files/flags/Testing/da39a3ee5e6b4b0d3255bfef95601890afd80709
	@${MKDIR} "${OBJECTDIR}/Source/fatfs" 
	@${RM} ${OBJECTDIR}/Source/fatfs/mmcPIC32.o.d 
	@${RM} ${OBJECTDIR}/Source/fatfs/mmcPIC32.o 
	${MP_CC}  $(MP_EXTRA_CC_PRE) -g -D__DEBUG   -fframe-base-loclist  -x c -c -mprocessor=$(MP_PROCESSOR_OPTION)  -O3 -funroll-loops -fomit-frame-pointer -fno-common -I"Source" -I"Source/Graphics" -I"Source/AT" -I"Source/286" -I"Source/PSRAM" -I"Source/EBI" -I"Source/Touch" -I"Source/fatfs" -MP -MMD -MF "${OBJECTDIR}/Source/fatfs/mmcPIC32.o.d" -o ${OBJECTDIR}/Source/fatfs/mmcPIC32.o Source/fatfs/mmcPIC32.c    -DXPRJ_Testing=$(CND_CONF)    $(COMPARISON_BUILD)  -DTESTING  -mdfp="${DFP_DIR}"  
	
${OBJECTDIR}/Source/Graphics/KD035HVFBA062.o: Source/Graphics/KD035HVFBA062.c  .generated_files/flags/Testing/7566e7d6be0104623ef1b6622d8deaabfedc1cb4 .generated_files/flags/Testing/da39a3ee5e6b4b0d3255bfef95601890afd80709
	@${MKDIR} "${OBJECTDIR}/Source/Graphics" 
	@${RM} ${OBJECTDIR}/Source/Graphics/KD035HVFBA062.o.d 
	@${RM} ${OBJECTDIR}/Source/Graphics/KD035HVFBA062.o 
	${MP_CC}  $(MP_EXTRA_CC_PRE) -g -D__DEBUG   -fframe-base-loclist  -x c -c -mprocessor=$(MP_PROCESSOR_OPTION)  -O3 -funroll-loops -fomit-frame-pointer -fno-common -I"Source" -I"Source/Graphics" -I"Source/AT" -I"Source/286" -I"Source/PSRAM" -I"Source/EBI" -I"Source/Touch" -I"Source/fatfs" -MP -MMD -MF "${OBJECTDIR}/Source/Graphics/KD035HVFBA062.o.d" -o ${OBJECTDIR}/Source/Graphics/KD035HVFBA062.o Source/Graphics/KD035HVFBA062.c    -DXPRJ_Testing=$(CND_CONF)    $(COMPARISON_BUILD)  -DTESTING  -mdfp="${DFP_DIR}"  
	
${OBJECTDIR}/Source/Graphics/Arial_Narow_21.o: Source/Graphics/Arial_Narow_21.c  .generated_files/flags/Testing/feef199a0beb09cec2dd31500952ccd4b17fca20 .generated_files/flags/Testing/da39a3ee5e6b4b0d3255bfef95601890afd80709
	@${MKDIR} "${OBJECTDIR}/Source/Graphics" 
	@${RM} ${OBJECTDIR}/Source/Graphics/Arial_Narow_21.o.d 
	@${RM} ${OBJECTDIR}/Source/Graphics/Arial_Narow_21.o 
	${MP_CC}  $(MP_EXTRA_CC_PRE) -g -D__DEBUG   -fframe-base-loclist  -x c -c -mprocessor=$(MP_PROCESSOR_OPTION)  -O3 -funroll-loops -fomit-frame-pointer -fno-common -I"Source" -I"Source/Graphics" -I"Source/AT" -I"Source/286" -I"Source/PSRAM" -I"Source/EBI" -I"Source/Touch" -I"Source/fatfs" -MP -MMD -MF "${OBJECTDIR}/Source/Graphics/Arial_Narow_21.o.d" -o ${OBJECTDIR}/Source/Graphics/Arial_Narow_21.o Source/Graphics/Arial_Narow_21.c    -DXPRJ_Testing=$(CND_CONF)    $(COMPARISON_BUILD)  -DTESTING  -mdfp="${DFP_DIR}"  
	
${OBJECTDIR}/Source/Graphics/Primitive.o: Source/Graphics/Primitive.c  .generated_files/flags/Testing/8f33fb746936ed56a259b48180f31659f0862498 .generated_files/flags/Testing/da39a3ee5e6b4b0d3255bfef95601890afd80709
	@${MKDIR} "${OBJECTDIR}/Source/Graphics" 
	@${RM} ${OBJECTDIR}/Source/Graphics/Primitive.o.d 
	@${RM} ${OBJECTDIR}/Source/Graphics/Primitive.o 
	${MP_CC}  $(MP_EXTRA_CC_PRE) -g -D__DEBUG   -fframe-base-loclist  -x c -c -mprocessor=$(MP_PROCESSOR_OPTION)  -O3 -funroll-loops -fomit-frame-pointer -fno-common -I"Source" -I"Source/Graphics" -I"Source/AT" -I"Source/286" -I"Source/PSRAM" -I"Source/EBI" -I"Source/Touch" -I"Source/fatfs" -MP -MMD -MF "${OBJECTDIR}/Source/Graphics/Primitive.o.d" -o ${OBJECTDIR}/Source/Graphics/Primitive.o Source/Graphics/Primitive.c    -DXPRJ_Testing=$(CND_CONF)    $(COMPARISON_BUILD)  -DTESTING  -mdfp="${DFP_DIR}"  
	
${OBJECTDIR}/Source/PSRAM/aps6404l.o: Source/PSRAM/aps6404l.c  .generated_files/flags/Testing/23c34602063d024bc404e59e8e4c8eb860a3415c .generated_files/flags/Testing/da39a3ee5e6b4b0d3255bfef95601890afd80709
	@${MKDIR} "${OBJECTDIR}/Source/PSRAM" 
	@${RM} ${OBJECTDIR}/Source/PSRAM/aps6404l.o.d 
	@${RM} ${OBJECTDIR}/Source/PSRAM/aps6404l.o 
	${MP_CC}  $(MP_EXTRA_CC_PRE) -g -D__DEBUG   -fframe-base-loclist  -x c -c -mprocessor=$(MP_PROCESSOR_OPTION)  -O3 -funroll-loops -fomit-frame-pointer -fno-common -I"Source" -I"Source/Graphics" -I"Source/AT" -I"Source/286" -I"Source/PSRAM" -I"Source/EBI" -I"Source/Touch" -I"Source/fatfs" -MP -MMD -MF "${OBJECTDIR}/Source/PSRAM/aps6404l.o.d" -o ${OBJECTDIR}/Source/PSRAM/aps6404l.o Source/PSRAM/aps6404l.c    -DXPRJ_Testing=$(CND_CONF)    $(COMPARISON_BUILD)  -DTESTING  -mdfp="${DFP_DIR}"  
	
${OBJECTDIR}/Source/Config_Bits.o: Source/Config_Bits.c  .generated_files/flags/Testing/600401222ee0c5b3da400e3a60323cddcf2c2e11 .generated_files/flags/Testing/da39a3ee5e6b4b0d3255bfef95601890afd80709
	@${MKDIR} "${OBJECTDIR}/Source" 
	@${RM} ${OBJECTDIR}/Source/Config_Bits.o.d 
	@${RM} ${OBJECTDIR}/Source/Config_Bits.o 
	${MP_CC}  $(MP_EXTRA_CC_PRE) -g -D__DEBUG   -fframe-base-loclist  -x c -c -mprocessor=$(MP_PROCESSOR_OPTION)  -O3 -funroll-loops -fomit-frame-pointer -fno-common -I"Source" -I"Source/Graphics" -I"Source/AT" -I"Source/286" -I"Source/PSRAM" -I"Source/EBI" -I"Source/Touch" -I"Source/fatfs" -MP -MMD -MF "${OBJECTDIR}/Source/Config_Bits.o.d" -o ${OBJECTDIR}/Source/Config_Bits.o Source/Config_Bits.c    -DXPRJ_Testing=$(CND_CONF)    $(COMPARISON_BUILD)  -DTESTING  -mdfp="${DFP_DIR}"  
	
${OBJECTDIR}/Source/UART.o: Source/UART.c  .generated_files/flags/Testing/2d11a972daf1700eefcf7f42feca5d7b44577b9f .generated_files/flags/Testing/da39a3ee5e6b4b0d3255bfef95601890afd80709
	@${MKDIR} "${OBJECTDIR}/Source" 
	@${RM} ${OBJECTDIR}/Source/UART.o.d 
	@${RM} ${OBJECTDIR}/Source/UART.o 
	${MP_CC}  $(MP_EXTRA_CC_PRE) -g -D__DEBUG   -fframe-base-loclist  -x c -c -mprocessor=$(MP_PROCESSOR_OPTION)  -O3 -funroll-loops -fomit-frame-pointer -fno-common -I"Source" -I"Source/Graphics" -I"Source/AT" -I"Source/286" -I"Source/PSRAM" -I"Source/EBI" -I"Source/Touch" -I"Source/fatfs" -MP -MMD -MF "${OBJECTDIR}/Source/UART.o.d" -o ${OBJECTDIR}/Source/UART.o Source/UART.c    -DXPRJ_Testing=$(CND_CONF)    $(COMPARISON_BUILD)  -DTESTING  -mdfp="${DFP_DIR}"  
	
${OBJECTDIR}/Source/Board.o: Source/Board.c  .generated_files/flags/Testing/1faa1778ada25b056d4b342032170ff15dac5971 .generated_files/flags/Testing/da39a3ee5e6b4b0d3255bfef95601890afd80709
	@${MKDIR} "${OBJECTDIR}/Source" 
	@${RM} ${OBJECTDIR}/Source/Board.o.d 
	@${RM} ${OBJECTDIR}/Source/Board.o 
	${MP_CC}  $(MP_EXTRA_CC_PRE) -g -D__DEBUG   -fframe-base-loclist  -x c -c -mprocessor=$(MP_PROCESSOR_OPTION)  -O3 -funroll-loops -fomit-frame-pointer -fno-common -I"Source" -I"Source/Graphics" -I"Source/AT" -I"Source/286" -I"Source/PSRAM" -I"Source/EBI" -I"Source/Touch" -I"Source/fatfs" -MP -MMD -MF "${OBJECTDIR}/Source/Board.o.d" -o ${OBJECTDIR}/Source/Board.o Source/Board.c    -DXPRJ_Testing=$(CND_CONF)    $(COMPARISON_BUILD)  -DTESTING  -mdfp="${DFP_DIR}"  
	
${OBJECTDIR}/Source/KeyBoard.o: Source/KeyBoard.c  .generated_files/flags/Testing/6a6a183e08e8f5db23fd5e8be85485128d04c0d2 .generated_files/flags/Testing/da39a3ee5e6b4b0d3255bfef95601890afd80709
	@${MKDIR} "${OBJECTDIR}/Source" 
	@${RM} ${OBJECTDIR}/Source/KeyBoard.o.d 
	@${RM} ${OBJECTDIR}/Source/KeyBoard.o 
	${MP_CC}  $(MP_EXTRA_CC_PRE) -g -D__DEBUG   -fframe-base-loclist  -x c -c -mprocessor=$(MP_PROCESSOR_OPTION)  -O3 -funroll-loops -fomit-frame-pointer -fno-common -I"Source" -I"Source/Graphics" -I"Source/AT" -I"Source/286" -I"Source/PSRAM" -I"Source/EBI" -I"Source/Touch" -I"Source/fatfs" -MP -MMD -MF "${OBJECTDIR}/Source/KeyBoard.o.d" -o ${OBJECTDIR}/Source/KeyBoard.o Source/KeyBoard.c    -DXPRJ_Testing=$(CND_CONF)    $(COMPARISON_BUILD)  -DTESTING  -mdfp="${DFP_DIR}"  
	
${OBJECTDIR}/Source/Sound.o: Source/Sound.c  .generated_files/flags/Testing/5915af06b50fb6df1cdd0e85016942e2436ad7bd .generated_files/flags/Testing/da39a3ee5e6b4b0d3255bfef95601890afd80709
	@${MKDIR} "${OBJECTDIR}/Source" 
	@${RM} ${OBJECTDIR}/Source/Sound.o.d 
	@${RM} ${OBJECTDIR}/Source/Sound.o 
	${MP_CC}  $(MP_EXTRA_CC_PRE) -g -D__DEBUG   -fframe-base-loclist  -x c -c -mprocessor=$(MP_PROCESSOR_OPTION)  -O3 -funroll-loops -fomit-frame-pointer -fno-common -I"Source" -I"Source/Graphics" -I"Source/AT" -I"Source/286" -I"Source/PSRAM" -I"Source/EBI" -I"Source/Touch" -I"Source/fatfs" -MP -MMD -MF "${OBJECTDIR}/Source/Sound.o.d" -o ${OBJECTDIR}/Source/Sound.o Source/Sound.c    -DXPRJ_Testing=$(CND_CONF)    $(COMPARISON_BUILD)  -DTESTING  -mdfp="${DFP_DIR}"  
	
${OBJECTDIR}/Source/PC_AT.o: Source/PC_AT.c  .generated_files/flags/Testing/6d51637de1a10fd97404e10465712f4ad92e9b34 .generated_files/flags/Testing/da39a3ee5e6b4b0d3255bfef95601890afd80709
	@${MKDIR} "${OBJECTDIR}/Source" 
	@${RM} ${OBJECTDIR}/Source/PC_AT.o.d 
	@${RM} ${OBJECTDIR}/Source/PC_AT.o 
	${MP_CC}  $(MP_EXTRA_CC_PRE) -g -D__DEBUG   -fframe-base-loclist  -x c -c -mprocessor=$(MP_PROCESSOR_OPTION)  -O3 -funroll-loops -fomit-frame-pointer -fno-common -I"Source" -I"Source/Graphics" -I"Source/AT" -I"Source/286" -I"Source/PSRAM" -I"Source/EBI" -I"Source/Touch" -I"Source/fatfs" -MP -MMD -MF "${OBJECTDIR}/Source/PC_AT.o.d" -o ${OBJECTDIR}/Source/PC_AT.o Source/PC_AT.c    -DXPRJ_Testing=$(CND_CONF)    $(COMPARISON_BUILD)  -DTESTING  -mdfp="${DFP_DIR}"  
	
${OBJECTDIR}/Source/Timer_Tact_286.o: Source/Timer_Tact_286.c  .generated_files/flags/Testing/7c1d41b9f53c2eb7ab0b8b75f9cf5e8fc620ef7b .generated_files/flags/Testing/da39a3ee5e6b4b0d3255bfef95601890afd80709
	@${MKDIR} "${OBJECTDIR}/Source" 
	@${RM} ${OBJECTDIR}/Source/Timer_Tact_286.o.d 
	@${RM} ${OBJECTDIR}/Source/Timer_Tact_286.o 
	${MP_CC}  $(MP_EXTRA_CC_PRE) -g -D__DEBUG   -fframe-base-loclist  -x c -c -mprocessor=$(MP_PROCESSOR_OPTION)  -O3 -funroll-loops -fomit-frame-pointer -fno-common -I"Source" -I"Source/Graphics" -I"Source/AT" -I"Source/286" -I"Source/PSRAM" -I"Source/EBI" -I"Source/Touch" -I"Source/fatfs" -MP -MMD -MF "${OBJECTDIR}/Source/Timer_Tact_286.o.d" -o ${OBJECTDIR}/Source/Timer_Tact_286.o Source/Timer_Tact_286.c    -DXPRJ_Testing=$(CND_CONF)    $(COMPARISON_BUILD)  -DTESTING  -mdfp="${DFP_DIR}"  
	
${OBJECTDIR}/Source/Timer.o: Source/Timer.c  .generated_files/flags/Testing/ec5d8fbc8e9eea060a1e466089961fe0cfb64de9 .generated_files/flags/Testing/da39a3ee5e6b4b0d3255bfef95601890afd80709
	@${MKDIR} "${OBJECTDIR}/Source" 
	@${RM} ${OBJECTDIR}/Source/Timer.o.d 
	@${RM} ${OBJECTDIR}/Source/Timer.o 
	${MP_CC}  $(MP_EXTRA_CC_PRE) -g -D__DEBUG   -fframe-base-loclist  -x c -c -mprocessor=$(MP_PROCESSOR_OPTION)  -O3 -funroll-loops -fomit-frame-pointer -fno-common -I"Source" -I"Source/Graphics" -I"Source/AT" -I"Source/286" -I"Source/PSRAM" -I"Source/EBI" -I"Source/Touch" -I"Source/fatfs" -MP -MMD -MF "${OBJECTDIR}/Source/Timer.o.d" -o ${OBJECTDIR}/Source/Timer.o Source/Timer.c    -DXPRJ_Testing=$(CND_CONF)    $(COMPARISON_BUILD)  -DTESTING  -mdfp="${DFP_DIR}"  
	
${OBJECTDIR}/Source/Touch/TouchScreen.o: Source/Touch/TouchScreen.c  .generated_files/flags/Testing/de182905abe711e52cb5378594366d7ef9769b2f .generated_files/flags/Testing/da39a3ee5e6b4b0d3255bfef95601890afd80709
	@${MKDIR} "${OBJECTDIR}/Source/Touch" 
	@${RM} ${OBJECTDIR}/Source/Touch/TouchScreen.o.d 
	@${RM} ${OBJECTDIR}/Source/Touch/TouchScreen.o 
	${MP_CC}  $(MP_EXTRA_CC_PRE) -g -D__DEBUG   -fframe-base-loclist  -x c -c -mprocessor=$(MP_PROCESSOR_OPTION)  -O3 -funroll-loops -fomit-frame-pointer -fno-common -I"Source" -I"Source/Graphics" -I"Source/AT" -I"Source/286" -I"Source/PSRAM" -I"Source/EBI" -I"Source/Touch" -I"Source/fatfs" -MP -MMD -MF "${OBJECTDIR}/Source/Touch/TouchScreen.o.d" -o ${OBJECTDIR}/Source/Touch/TouchScreen.o Source/Touch/TouchScreen.c    -DXPRJ_Testing=$(CND_CONF)    $(COMPARISON_BUILD)  -DTESTING  -mdfp="${DFP_DIR}"  
	
${OBJECTDIR}/Source/Touch/Touch_I2C.o: Source/Touch/Touch_I2C.c  .generated_files/flags/Testing/7910195055145204e8f55c76467e2986c02d034d .generated_files/flags/Testing/da39a3ee5e6b4b0d3255bfef95601890afd80709
	@${MKDIR} "${OBJECTDIR}/Source/Touch" 
	@${RM} ${OBJECTDIR}/Source/Touch/Touch_I2C.o.d 
	@${RM} ${OBJECTDIR}/Source/Touch/Touch_I2C.o 
	${MP_CC}  $(MP_EXTRA_CC_PRE) -g -D__DEBUG   -fframe-base-loclist  -x c -c -mprocessor=$(MP_PROCESSOR_OPTION)  -O3 -funroll-loops -fomit-frame-pointer -fno-common -I"Source" -I"Source/Graphics" -I"Source/AT" -I"Source/286" -I"Source/PSRAM" -I"Source/EBI" -I"Source/Touch" -I"Source/fatfs" -MP -MMD -MF "${OBJECTDIR}/Source/Touch/Touch_I2C.o.d" -o ${OBJECTDIR}/Source/Touch/Touch_I2C.o Source/Touch/Touch_I2C.c    -DXPRJ_Testing=$(CND_CONF)    $(COMPARISON_BUILD)  -DTESTING  -mdfp="${DFP_DIR}"  
	
else
${OBJECTDIR}/Source/286/i286.o: Source/286/i286.c  .generated_files/flags/Testing/1502078fcd98bfa3280aa2ac305511c52d0d7ce4 .generated_files/flags/Testing/da39a3ee5e6b4b0d3255bfef95601890afd80709
	@${MKDIR} "${OBJECTDIR}/Source/286" 
	@${RM} ${OBJECTDIR}/Source/286/i286.o.d 
	@${RM} ${OBJECTDIR}/Source/286/i286.o 
	${MP_CC}  $(MP_EXTRA_CC_PRE)  -g -x c -c -mprocessor=$(MP_PROCESSOR_OPTION)  -O3 -funroll-loops -fomit-frame-pointer -fno-common -I"Source" -I"Source/Graphics" -I"Source/AT" -I"Source/286" -I"Source/PSRAM" -I"Source/EBI" -I"Source/Touch" -I"Source/fatfs" -MP -MMD -MF "${OBJECTDIR}/Source/286/i286.o.d" -o ${OBJECTDIR}/Source/286/i286.o Source/286/i286.c    -DXPRJ_Testing=$(CND_CONF)    $(COMPARISON_BUILD)  -DTESTING  -mdfp="${DFP_DIR}"  
	
${OBJECTDIR}/Source/286/i286_pm.o: Source/286/i286_pm.c  .generated_files/flags/Testing/6b494474ce026e96dce2028ea971514d1d9e96fb .generated_files/flags/Testing/da39a3ee5e6b4b0d3255bfef95601890afd80709
	@${MKDIR} "${OBJECTDIR}/Source/286" 
	@${RM} ${OBJECTDIR}/Source/286/i286_pm.o.d 
	@${RM} ${OBJECTDIR}/Source/286/i286_pm.o 
	${MP_CC}  $(MP_EXTRA_CC_PRE)  -g -x c -c -mprocessor=$(MP_PROCESSOR_OPTION)  -O3 -funroll-loops -fomit-frame-pointer -fno-common -I"Source" -I"Source/Graphics" -I"Source/AT" -I"Source/286" -I"Source/PSRAM" -I"Source/EBI" -I"Source/Touch" -I"Source/fatfs" -MP -MMD -MF "${OBJECTDIR}/Source/286/i286_pm.o.d" -o ${OBJECTDIR}/Source/286/i286_pm.o Source/286/i286_pm.c    -DXPRJ_Testing=$(CND_CONF)    $(COMPARISON_BUILD)  -DTESTING  -mdfp="${DFP_DIR}"  
	
${OBJECTDIR}/Source/AT/pc_at.o: Source/AT/pc_at.c  .generated_files/flags/Testing/e19a2b1be934a27677a9eabf63cb6a7cf770f21f .generated_files/flags/Testing/da39a3ee5e6b4b0d3255bfef95601890afd80709
	@${MKDIR} "${OBJECTDIR}/Source/AT" 
	@${RM} ${OBJECTDIR}/Source/AT/pc_at.o.d 
	@${RM} ${OBJECTDIR}/Source/AT/pc_at.o 
	${MP_CC}  $(MP_EXTRA_CC_PRE)  -g -x c -c -mprocessor=$(MP_PROCESSOR_OPTION)  -O3 -funroll-loops -fomit-frame-pointer -fno-common -I"Source" -I"Source/Graphics" -I"Source/AT" -I"Source/286" -I"Source/PSRAM" -I"Source/EBI" -I"Source/Touch" -I"Source/fatfs" -MP -MMD -MF "${OBJECTDIR}/Source/AT/pc_at.o.d" -o ${OBJECTDIR}/Source/AT/pc_at.o Source/AT/pc_at.c    -DXPRJ_Testing=$(CND_CONF)    $(COMPARISON_BUILD)  -DTESTING  -mdfp="${DFP_DIR}"  
	
${OBJECTDIR}/Source/AT/cga.o: Source/AT/cga.c  .generated_files/flags/Testing/e81a6b94a9b5f6ec516627e0b76ce1308f38cea .generated_files/flags/Testing/da39a3ee5e6b4b0d3255bfef95601890afd80709
	@${MKDIR} "${OBJECTDIR}/Source/AT" 
	@${RM} ${OBJECTDIR}/Source/AT/cga.o.d 
	@${RM} ${OBJECTDIR}/Source/AT/cga.o 
	${MP_CC}  $(MP_EXTRA_CC_PRE)  -g -x c -c -mprocessor=$(MP_PROCESSOR_OPTION)  -O3 -funroll-loops -fomit-frame-pointer -fno-common -I"Source" -I"Source/Graphics" -I"Source/AT" -I"Source/286" -I"Source/PSRAM" -I"Source/EBI" -I"Source/Touch" -I"Source/fatfs" -MP -MMD -MF "${OBJECTDIR}/Source/AT/cga.o.d" -o ${OBJECTDIR}/Source/AT/cga.o Source/AT/cga.c    -DXPRJ_Testing=$(CND_CONF)    $(COMPARISON_BUILD)  -DTESTING  -mdfp="${DFP_DIR}"  
	
${OBJECTDIR}/Source/AT/ega.o: Source/AT/ega.c  .generated_files/flags/Testing/fad56249f589570ca20bf937b2fe620037fdebac .generated_files/flags/Testing/da39a3ee5e6b4b0d3255bfef95601890afd80709
	@${MKDIR} "${OBJECTDIR}/Source/AT" 
	@${RM} ${OBJECTDIR}/Source/AT/ega.o.d 
	@${RM} ${OBJECTDIR}/Source/AT/ega.o 
	${MP_CC}  $(MP_EXTRA_CC_PRE)  -g -x c -c -mprocessor=$(MP_PROCESSOR_OPTION)  -O3 -funroll-loops -fomit-frame-pointer -fno-common -I"Source" -I"Source/Graphics" -I"Source/AT" -I"Source/286" -I"Source/PSRAM" -I"Source/EBI" -I"Source/Touch" -I"Source/fatfs" -MP -MMD -MF "${OBJECTDIR}/Source/AT/ega.o.d" -o ${OBJECTDIR}/Source/AT/ega.o Source/AT/ega.c    -DXPRJ_Testing=$(CND_CONF)    $(COMPARISON_BUILD)  -DTESTING  -mdfp="${DFP_DIR}"  
	
${OBJECTDIR}/Source/AT/mouse.o: Source/AT/mouse.c  .generated_files/flags/Testing/ecdf12fd824afa34c1bf0d1d6b5c275abf79151d .generated_files/flags/Testing/da39a3ee5e6b4b0d3255bfef95601890afd80709
	@${MKDIR} "${OBJECTDIR}/Source/AT" 
	@${RM} ${OBJECTDIR}/Source/AT/mouse.o.d 
	@${RM} ${OBJECTDIR}/Source/AT/mouse.o 
	${MP_CC}  $(MP_EXTRA_CC_PRE)  -g -x c -c -mprocessor=$(MP_PROCESSOR_OPTION)  -O3 -funroll-loops -fomit-frame-pointer -fno-common -I"Source" -I"Source/Graphics" -I"Source/AT" -I"Source/286" -I"Source/PSRAM" -I"Source/EBI" -I"Source/Touch" -I"Source/fatfs" -MP -MMD -MF "${OBJECTDIR}/Source/AT/mouse.o.d" -o ${OBJECTDIR}/Source/AT/mouse.o Source/AT/mouse.c    -DXPRJ_Testing=$(CND_CONF)    $(COMPARISON_BUILD)  -DTESTING  -mdfp="${DFP_DIR}"  
${OBJECTDIR}/Source/AT/sblaster.o: Source/AT/sblaster.c  .generated_files/flags/Testing/ecdf12fd824afa34c1bf0d1d6b5c275abf79151d .generated_files/flags/Testing/da39a3ee5e6b4b0d3255bfef95601890afd80709
	@${MKDIR} "${OBJECTDIR}/Source/AT" 
	@${RM} ${OBJECTDIR}/Source/AT/sblaster.o.d 
	@${RM} ${OBJECTDIR}/Source/AT/sblaster.o 
	${MP_CC}  $(MP_EXTRA_CC_PRE)  -g -x c -c -mprocessor=$(MP_PROCESSOR_OPTION)  -O3 -funroll-loops -fomit-frame-pointer -fno-common -I"Source" -I"Source/Graphics" -I"Source/AT" -I"Source/286" -I"Source/PSRAM" -I"Source/EBI" -I"Source/Touch" -I"Source/fatfs" -MP -MMD -MF "${OBJECTDIR}/Source/AT/sblaster.o.d" -o ${OBJECTDIR}/Source/AT/sblaster.o Source/AT/sblaster.c    -DXPRJ_Testing=$(CND_CONF)    $(COMPARISON_BUILD)  -DTESTING  -mdfp="${DFP_DIR}"  
${OBJECTDIR}/Source/AT/opl2.o: Source/AT/opl2.c  .generated_files/flags/Testing/ecdf12fd824afa34c1bf0d1d6b5c275abf79151d .generated_files/flags/Testing/da39a3ee5e6b4b0d3255bfef95601890afd80709
	@${MKDIR} "${OBJECTDIR}/Source/AT" 
	@${RM} ${OBJECTDIR}/Source/AT/opl2.o.d 
	@${RM} ${OBJECTDIR}/Source/AT/opl2.o 
	${MP_CC}  $(MP_EXTRA_CC_PRE)  -g -x c -c -mprocessor=$(MP_PROCESSOR_OPTION)  -O3 -funroll-loops -fomit-frame-pointer -fno-common -I"Source" -I"Source/Graphics" -I"Source/AT" -I"Source/286" -I"Source/PSRAM" -I"Source/EBI" -I"Source/Touch" -I"Source/fatfs" -MP -MMD -MF "${OBJECTDIR}/Source/AT/opl2.o.d" -o ${OBJECTDIR}/Source/AT/opl2.o Source/AT/opl2.c    -DXPRJ_Testing=$(CND_CONF)    $(COMPARISON_BUILD)  -DTESTING  -mdfp="${DFP_DIR}"  
	
${OBJECTDIR}/Source/AT/bios_hle.o: Source/AT/bios_hle.c  .generated_files/flags/Testing/4a4d8ce65a1f8678e65099348daba59279653d40 .generated_files/flags/Testing/da39a3ee5e6b4b0d3255bfef95601890afd80709
	@${MKDIR} "${OBJECTDIR}/Source/AT" 
	@${RM} ${OBJECTDIR}/Source/AT/bios_hle.o.d 
	@${RM} ${OBJECTDIR}/Source/AT/bios_hle.o 
	${MP_CC}  $(MP_EXTRA_CC_PRE)  -g -x c -c -mprocessor=$(MP_PROCESSOR_OPTION)  -O3 -funroll-loops -fomit-frame-pointer -fno-common -I"Source" -I"Source/Graphics" -I"Source/AT" -I"Source/286" -I"Source/PSRAM" -I"Source/EBI" -I"Source/Touch" -I"Source/fatfs" -MP -MMD -MF "${OBJECTDIR}/Source/AT/bios_hle.o.d" -o ${OBJECTDIR}/Source/AT/bios_hle.o Source/AT/bios_hle.c    -DXPRJ_Testing=$(CND_CONF)    $(COMPARISON_BUILD)  -DTESTING  -mdfp="${DFP_DIR}"  
	
${OBJECTDIR}/Source/AT/disk_at.o: Source/AT/disk_at.c  .generated_files/flags/Testing/38ec05a87959acd4e1ed37c2bdc07d78fc490de5 .generated_files/flags/Testing/da39a3ee5e6b4b0d3255bfef95601890afd80709
	@${MKDIR} "${OBJECTDIR}/Source/AT" 
	@${RM} ${OBJECTDIR}/Source/AT/disk_at.o.d 
	@${RM} ${OBJECTDIR}/Source/AT/disk_at.o 
	${MP_CC}  $(MP_EXTRA_CC_PRE)  -g -x c -c -mprocessor=$(MP_PROCESSOR_OPTION)  -O3 -funroll-loops -fomit-frame-pointer -fno-common -I"Source" -I"Source/Graphics" -I"Source/AT" -I"Source/286" -I"Source/PSRAM" -I"Source/EBI" -I"Source/Touch" -I"Source/fatfs" -MP -MMD -MF "${OBJECTDIR}/Source/AT/disk_at.o.d" -o ${OBJECTDIR}/Source/AT/disk_at.o Source/AT/disk_at.c    -DXPRJ_Testing=$(CND_CONF)    $(COMPARISON_BUILD)  -DTESTING  -mdfp="${DFP_DIR}"  
	
${OBJECTDIR}/Source/AT/ems.o: Source/AT/ems.c  .generated_files/flags/Testing/9001ed5b6cb1c4fa91925ca1a413b1e19b731789 .generated_files/flags/Testing/da39a3ee5e6b4b0d3255bfef95601890afd80709
	@${MKDIR} "${OBJECTDIR}/Source/AT" 
	@${RM} ${OBJECTDIR}/Source/AT/ems.o.d 
	@${RM} ${OBJECTDIR}/Source/AT/ems.o 
	${MP_CC}  $(MP_EXTRA_CC_PRE)  -g -x c -c -mprocessor=$(MP_PROCESSOR_OPTION)  -O3 -funroll-loops -fomit-frame-pointer -fno-common -I"Source" -I"Source/Graphics" -I"Source/AT" -I"Source/286" -I"Source/PSRAM" -I"Source/EBI" -I"Source/Touch" -I"Source/fatfs" -MP -MMD -MF "${OBJECTDIR}/Source/AT/ems.o.d" -o ${OBJECTDIR}/Source/AT/ems.o Source/AT/ems.c    -DXPRJ_Testing=$(CND_CONF)    $(COMPARISON_BUILD)  -DTESTING  -mdfp="${DFP_DIR}"  
	
${OBJECTDIR}/Source/EBI/EBI.o: Source/EBI/EBI.c  .generated_files/flags/Testing/e3c930b332bcf2cbed9f18b9a1846978b88911d3 .generated_files/flags/Testing/da39a3ee5e6b4b0d3255bfef95601890afd80709
	@${MKDIR} "${OBJECTDIR}/Source/EBI" 
	@${RM} ${OBJECTDIR}/Source/EBI/EBI.o.d 
	@${RM} ${OBJECTDIR}/Source/EBI/EBI.o 
	${MP_CC}  $(MP_EXTRA_CC_PRE)  -g -x c -c -mprocessor=$(MP_PROCESSOR_OPTION)  -O3 -funroll-loops -fomit-frame-pointer -fno-common -I"Source" -I"Source/Graphics" -I"Source/AT" -I"Source/286" -I"Source/PSRAM" -I"Source/EBI" -I"Source/Touch" -I"Source/fatfs" -MP -MMD -MF "${OBJECTDIR}/Source/EBI/EBI.o.d" -o ${OBJECTDIR}/Source/EBI/EBI.o Source/EBI/EBI.c    -DXPRJ_Testing=$(CND_CONF)    $(COMPARISON_BUILD)  -DTESTING  -mdfp="${DFP_DIR}"  
	
${OBJECTDIR}/Source/fatfs/fatFS_Service.o: Source/fatfs/fatFS_Service.c  .generated_files/flags/Testing/fb9b01273d780d51e850bc37afd93a4a2abbda1e .generated_files/flags/Testing/da39a3ee5e6b4b0d3255bfef95601890afd80709
	@${MKDIR} "${OBJECTDIR}/Source/fatfs" 
	@${RM} ${OBJECTDIR}/Source/fatfs/fatFS_Service.o.d 
	@${RM} ${OBJECTDIR}/Source/fatfs/fatFS_Service.o 
	${MP_CC}  $(MP_EXTRA_CC_PRE)  -g -x c -c -mprocessor=$(MP_PROCESSOR_OPTION)  -O3 -funroll-loops -fomit-frame-pointer -fno-common -I"Source" -I"Source/Graphics" -I"Source/AT" -I"Source/286" -I"Source/PSRAM" -I"Source/EBI" -I"Source/Touch" -I"Source/fatfs" -MP -MMD -MF "${OBJECTDIR}/Source/fatfs/fatFS_Service.o.d" -o ${OBJECTDIR}/Source/fatfs/fatFS_Service.o Source/fatfs/fatFS_Service.c    -DXPRJ_Testing=$(CND_CONF)    $(COMPARISON_BUILD)  -DTESTING  -mdfp="${DFP_DIR}"  
	
${OBJECTDIR}/Source/fatfs/ff.o: Source/fatfs/ff.c  .generated_files/flags/Testing/dc2561c18c66dc62ca053b315a1e03cfa60f3ce .generated_files/flags/Testing/da39a3ee5e6b4b0d3255bfef95601890afd80709
	@${MKDIR} "${OBJECTDIR}/Source/fatfs" 
	@${RM} ${OBJECTDIR}/Source/fatfs/ff.o.d 
	@${RM} ${OBJECTDIR}/Source/fatfs/ff.o 
	${MP_CC}  $(MP_EXTRA_CC_PRE)  -g -x c -c -mprocessor=$(MP_PROCESSOR_OPTION)  -O3 -funroll-loops -fomit-frame-pointer -fno-common -I"Source" -I"Source/Graphics" -I"Source/AT" -I"Source/286" -I"Source/PSRAM" -I"Source/EBI" -I"Source/Touch" -I"Source/fatfs" -MP -MMD -MF "${OBJECTDIR}/Source/fatfs/ff.o.d" -o ${OBJECTDIR}/Source/fatfs/ff.o Source/fatfs/ff.c    -DXPRJ_Testing=$(CND_CONF)    $(COMPARISON_BUILD)  -DTESTING  -mdfp="${DFP_DIR}"  
	
${OBJECTDIR}/Source/fatfs/ffsystem.o: Source/fatfs/ffsystem.c  .generated_files/flags/Testing/447c90879fd486a911d86eef843fd8b14d2ca5cb .generated_files/flags/Testing/da39a3ee5e6b4b0d3255bfef95601890afd80709
	@${MKDIR} "${OBJECTDIR}/Source/fatfs" 
	@${RM} ${OBJECTDIR}/Source/fatfs/ffsystem.o.d 
	@${RM} ${OBJECTDIR}/Source/fatfs/ffsystem.o 
	${MP_CC}  $(MP_EXTRA_CC_PRE)  -g -x c -c -mprocessor=$(MP_PROCESSOR_OPTION)  -O3 -funroll-loops -fomit-frame-pointer -fno-common -I"Source" -I"Source/Graphics" -I"Source/AT" -I"Source/286" -I"Source/PSRAM" -I"Source/EBI" -I"Source/Touch" -I"Source/fatfs" -MP -MMD -MF "${OBJECTDIR}/Source/fatfs/ffsystem.o.d" -o ${OBJECTDIR}/Source/fatfs/ffsystem.o Source/fatfs/ffsystem.c    -DXPRJ_Testing=$(CND_CONF)    $(COMPARISON_BUILD)  -DTESTING  -mdfp="${DFP_DIR}"  
	
${OBJECTDIR}/Source/fatfs/ffunicode.o: Source/fatfs/ffunicode.c  .generated_files/flags/Testing/3e7e2cb7d97172b56552adc60441fe333d3858c2 .generated_files/flags/Testing/da39a3ee5e6b4b0d3255bfef95601890afd80709
	@${MKDIR} "${OBJECTDIR}/Source/fatfs" 
	@${RM} ${OBJECTDIR}/Source/fatfs/ffunicode.o.d 
	@${RM} ${OBJECTDIR}/Source/fatfs/ffunicode.o 
	${MP_CC}  $(MP_EXTRA_CC_PRE)  -g -x c -c -mprocessor=$(MP_PROCESSOR_OPTION)  -O3 -funroll-loops -fomit-frame-pointer -fno-common -I"Source" -I"Source/Graphics" -I"Source/AT" -I"Source/286" -I"Source/PSRAM" -I"Source/EBI" -I"Source/Touch" -I"Source/fatfs" -MP -MMD -MF "${OBJECTDIR}/Source/fatfs/ffunicode.o.d" -o ${OBJECTDIR}/Source/fatfs/ffunicode.o Source/fatfs/ffunicode.c    -DXPRJ_Testing=$(CND_CONF)    $(COMPARISON_BUILD)  -DTESTING  -mdfp="${DFP_DIR}"  
	
${OBJECTDIR}/Source/fatfs/mmcPIC32.o: Source/fatfs/mmcPIC32.c  .generated_files/flags/Testing/c5228346f7af176cf1fc0539ee7b35e914b6b5cb .generated_files/flags/Testing/da39a3ee5e6b4b0d3255bfef95601890afd80709
	@${MKDIR} "${OBJECTDIR}/Source/fatfs" 
	@${RM} ${OBJECTDIR}/Source/fatfs/mmcPIC32.o.d 
	@${RM} ${OBJECTDIR}/Source/fatfs/mmcPIC32.o 
	${MP_CC}  $(MP_EXTRA_CC_PRE)  -g -x c -c -mprocessor=$(MP_PROCESSOR_OPTION)  -O3 -funroll-loops -fomit-frame-pointer -fno-common -I"Source" -I"Source/Graphics" -I"Source/AT" -I"Source/286" -I"Source/PSRAM" -I"Source/EBI" -I"Source/Touch" -I"Source/fatfs" -MP -MMD -MF "${OBJECTDIR}/Source/fatfs/mmcPIC32.o.d" -o ${OBJECTDIR}/Source/fatfs/mmcPIC32.o Source/fatfs/mmcPIC32.c    -DXPRJ_Testing=$(CND_CONF)    $(COMPARISON_BUILD)  -DTESTING  -mdfp="${DFP_DIR}"  
	
${OBJECTDIR}/Source/Graphics/KD035HVFBA062.o: Source/Graphics/KD035HVFBA062.c  .generated_files/flags/Testing/2105961c2c9ebc5fc112eee2182166181c86cfae .generated_files/flags/Testing/da39a3ee5e6b4b0d3255bfef95601890afd80709
	@${MKDIR} "${OBJECTDIR}/Source/Graphics" 
	@${RM} ${OBJECTDIR}/Source/Graphics/KD035HVFBA062.o.d 
	@${RM} ${OBJECTDIR}/Source/Graphics/KD035HVFBA062.o 
	${MP_CC}  $(MP_EXTRA_CC_PRE)  -g -x c -c -mprocessor=$(MP_PROCESSOR_OPTION)  -O3 -funroll-loops -fomit-frame-pointer -fno-common -I"Source" -I"Source/Graphics" -I"Source/AT" -I"Source/286" -I"Source/PSRAM" -I"Source/EBI" -I"Source/Touch" -I"Source/fatfs" -MP -MMD -MF "${OBJECTDIR}/Source/Graphics/KD035HVFBA062.o.d" -o ${OBJECTDIR}/Source/Graphics/KD035HVFBA062.o Source/Graphics/KD035HVFBA062.c    -DXPRJ_Testing=$(CND_CONF)    $(COMPARISON_BUILD)  -DTESTING  -mdfp="${DFP_DIR}"  
	
${OBJECTDIR}/Source/Graphics/Arial_Narow_21.o: Source/Graphics/Arial_Narow_21.c  .generated_files/flags/Testing/1cbbaf7f77323ddb702c06a0140dc0bf73d55b0c .generated_files/flags/Testing/da39a3ee5e6b4b0d3255bfef95601890afd80709
	@${MKDIR} "${OBJECTDIR}/Source/Graphics" 
	@${RM} ${OBJECTDIR}/Source/Graphics/Arial_Narow_21.o.d 
	@${RM} ${OBJECTDIR}/Source/Graphics/Arial_Narow_21.o 
	${MP_CC}  $(MP_EXTRA_CC_PRE)  -g -x c -c -mprocessor=$(MP_PROCESSOR_OPTION)  -O3 -funroll-loops -fomit-frame-pointer -fno-common -I"Source" -I"Source/Graphics" -I"Source/AT" -I"Source/286" -I"Source/PSRAM" -I"Source/EBI" -I"Source/Touch" -I"Source/fatfs" -MP -MMD -MF "${OBJECTDIR}/Source/Graphics/Arial_Narow_21.o.d" -o ${OBJECTDIR}/Source/Graphics/Arial_Narow_21.o Source/Graphics/Arial_Narow_21.c    -DXPRJ_Testing=$(CND_CONF)    $(COMPARISON_BUILD)  -DTESTING  -mdfp="${DFP_DIR}"  
	
${OBJECTDIR}/Source/Graphics/Primitive.o: Source/Graphics/Primitive.c  .generated_files/flags/Testing/4add09f29c747f51184f933f1b302d2cece95baa .generated_files/flags/Testing/da39a3ee5e6b4b0d3255bfef95601890afd80709
	@${MKDIR} "${OBJECTDIR}/Source/Graphics" 
	@${RM} ${OBJECTDIR}/Source/Graphics/Primitive.o.d 
	@${RM} ${OBJECTDIR}/Source/Graphics/Primitive.o 
	${MP_CC}  $(MP_EXTRA_CC_PRE)  -g -x c -c -mprocessor=$(MP_PROCESSOR_OPTION)  -O3 -funroll-loops -fomit-frame-pointer -fno-common -I"Source" -I"Source/Graphics" -I"Source/AT" -I"Source/286" -I"Source/PSRAM" -I"Source/EBI" -I"Source/Touch" -I"Source/fatfs" -MP -MMD -MF "${OBJECTDIR}/Source/Graphics/Primitive.o.d" -o ${OBJECTDIR}/Source/Graphics/Primitive.o Source/Graphics/Primitive.c    -DXPRJ_Testing=$(CND_CONF)    $(COMPARISON_BUILD)  -DTESTING  -mdfp="${DFP_DIR}"  
	
${OBJECTDIR}/Source/PSRAM/aps6404l.o: Source/PSRAM/aps6404l.c  .generated_files/flags/Testing/99f3daf3cfb60cc6d650b8863a22e33a72fadda0 .generated_files/flags/Testing/da39a3ee5e6b4b0d3255bfef95601890afd80709
	@${MKDIR} "${OBJECTDIR}/Source/PSRAM" 
	@${RM} ${OBJECTDIR}/Source/PSRAM/aps6404l.o.d 
	@${RM} ${OBJECTDIR}/Source/PSRAM/aps6404l.o 
	${MP_CC}  $(MP_EXTRA_CC_PRE)  -g -x c -c -mprocessor=$(MP_PROCESSOR_OPTION)  -O3 -funroll-loops -fomit-frame-pointer -fno-common -I"Source" -I"Source/Graphics" -I"Source/AT" -I"Source/286" -I"Source/PSRAM" -I"Source/EBI" -I"Source/Touch" -I"Source/fatfs" -MP -MMD -MF "${OBJECTDIR}/Source/PSRAM/aps6404l.o.d" -o ${OBJECTDIR}/Source/PSRAM/aps6404l.o Source/PSRAM/aps6404l.c    -DXPRJ_Testing=$(CND_CONF)    $(COMPARISON_BUILD)  -DTESTING  -mdfp="${DFP_DIR}"  
	
${OBJECTDIR}/Source/Config_Bits.o: Source/Config_Bits.c  .generated_files/flags/Testing/f37feff5d56feec212e294d58792ecde78864cb8 .generated_files/flags/Testing/da39a3ee5e6b4b0d3255bfef95601890afd80709
	@${MKDIR} "${OBJECTDIR}/Source" 
	@${RM} ${OBJECTDIR}/Source/Config_Bits.o.d 
	@${RM} ${OBJECTDIR}/Source/Config_Bits.o 
	${MP_CC}  $(MP_EXTRA_CC_PRE)  -g -x c -c -mprocessor=$(MP_PROCESSOR_OPTION)  -O3 -funroll-loops -fomit-frame-pointer -fno-common -I"Source" -I"Source/Graphics" -I"Source/AT" -I"Source/286" -I"Source/PSRAM" -I"Source/EBI" -I"Source/Touch" -I"Source/fatfs" -MP -MMD -MF "${OBJECTDIR}/Source/Config_Bits.o.d" -o ${OBJECTDIR}/Source/Config_Bits.o Source/Config_Bits.c    -DXPRJ_Testing=$(CND_CONF)    $(COMPARISON_BUILD)  -DTESTING  -mdfp="${DFP_DIR}"  
	
${OBJECTDIR}/Source/UART.o: Source/UART.c  .generated_files/flags/Testing/b2d6f9fe24d47172de6fc5ca26b1820eafbb617d .generated_files/flags/Testing/da39a3ee5e6b4b0d3255bfef95601890afd80709
	@${MKDIR} "${OBJECTDIR}/Source" 
	@${RM} ${OBJECTDIR}/Source/UART.o.d 
	@${RM} ${OBJECTDIR}/Source/UART.o 
	${MP_CC}  $(MP_EXTRA_CC_PRE)  -g -x c -c -mprocessor=$(MP_PROCESSOR_OPTION)  -O3 -funroll-loops -fomit-frame-pointer -fno-common -I"Source" -I"Source/Graphics" -I"Source/AT" -I"Source/286" -I"Source/PSRAM" -I"Source/EBI" -I"Source/Touch" -I"Source/fatfs" -MP -MMD -MF "${OBJECTDIR}/Source/UART.o.d" -o ${OBJECTDIR}/Source/UART.o Source/UART.c    -DXPRJ_Testing=$(CND_CONF)    $(COMPARISON_BUILD)  -DTESTING  -mdfp="${DFP_DIR}"  
	
${OBJECTDIR}/Source/Board.o: Source/Board.c  .generated_files/flags/Testing/441cd755dc9092a81a05b466c5b6e7a435559154 .generated_files/flags/Testing/da39a3ee5e6b4b0d3255bfef95601890afd80709
	@${MKDIR} "${OBJECTDIR}/Source" 
	@${RM} ${OBJECTDIR}/Source/Board.o.d 
	@${RM} ${OBJECTDIR}/Source/Board.o 
	${MP_CC}  $(MP_EXTRA_CC_PRE)  -g -x c -c -mprocessor=$(MP_PROCESSOR_OPTION)  -O3 -funroll-loops -fomit-frame-pointer -fno-common -I"Source" -I"Source/Graphics" -I"Source/AT" -I"Source/286" -I"Source/PSRAM" -I"Source/EBI" -I"Source/Touch" -I"Source/fatfs" -MP -MMD -MF "${OBJECTDIR}/Source/Board.o.d" -o ${OBJECTDIR}/Source/Board.o Source/Board.c    -DXPRJ_Testing=$(CND_CONF)    $(COMPARISON_BUILD)  -DTESTING  -mdfp="${DFP_DIR}"  
	
${OBJECTDIR}/Source/KeyBoard.o: Source/KeyBoard.c  .generated_files/flags/Testing/43f42b06e3597f5b4d3ff3805a4d93d08941743a .generated_files/flags/Testing/da39a3ee5e6b4b0d3255bfef95601890afd80709
	@${MKDIR} "${OBJECTDIR}/Source" 
	@${RM} ${OBJECTDIR}/Source/KeyBoard.o.d 
	@${RM} ${OBJECTDIR}/Source/KeyBoard.o 
	${MP_CC}  $(MP_EXTRA_CC_PRE)  -g -x c -c -mprocessor=$(MP_PROCESSOR_OPTION)  -O3 -funroll-loops -fomit-frame-pointer -fno-common -I"Source" -I"Source/Graphics" -I"Source/AT" -I"Source/286" -I"Source/PSRAM" -I"Source/EBI" -I"Source/Touch" -I"Source/fatfs" -MP -MMD -MF "${OBJECTDIR}/Source/KeyBoard.o.d" -o ${OBJECTDIR}/Source/KeyBoard.o Source/KeyBoard.c    -DXPRJ_Testing=$(CND_CONF)    $(COMPARISON_BUILD)  -DTESTING  -mdfp="${DFP_DIR}"  
	
${OBJECTDIR}/Source/Sound.o: Source/Sound.c  .generated_files/flags/Testing/5f59afaca4e414ef85234f656e10813df44330e6 .generated_files/flags/Testing/da39a3ee5e6b4b0d3255bfef95601890afd80709
	@${MKDIR} "${OBJECTDIR}/Source" 
	@${RM} ${OBJECTDIR}/Source/Sound.o.d 
	@${RM} ${OBJECTDIR}/Source/Sound.o 
	${MP_CC}  $(MP_EXTRA_CC_PRE)  -g -x c -c -mprocessor=$(MP_PROCESSOR_OPTION)  -O3 -funroll-loops -fomit-frame-pointer -fno-common -I"Source" -I"Source/Graphics" -I"Source/AT" -I"Source/286" -I"Source/PSRAM" -I"Source/EBI" -I"Source/Touch" -I"Source/fatfs" -MP -MMD -MF "${OBJECTDIR}/Source/Sound.o.d" -o ${OBJECTDIR}/Source/Sound.o Source/Sound.c    -DXPRJ_Testing=$(CND_CONF)    $(COMPARISON_BUILD)  -DTESTING  -mdfp="${DFP_DIR}"  
	
${OBJECTDIR}/Source/PC_AT.o: Source/PC_AT.c  .generated_files/flags/Testing/efb3b9e2a2d56c2314510e1081ff8f203eb5b9ad .generated_files/flags/Testing/da39a3ee5e6b4b0d3255bfef95601890afd80709
	@${MKDIR} "${OBJECTDIR}/Source" 
	@${RM} ${OBJECTDIR}/Source/PC_AT.o.d 
	@${RM} ${OBJECTDIR}/Source/PC_AT.o 
	${MP_CC}  $(MP_EXTRA_CC_PRE)  -g -x c -c -mprocessor=$(MP_PROCESSOR_OPTION)  -O3 -funroll-loops -fomit-frame-pointer -fno-common -I"Source" -I"Source/Graphics" -I"Source/AT" -I"Source/286" -I"Source/PSRAM" -I"Source/EBI" -I"Source/Touch" -I"Source/fatfs" -MP -MMD -MF "${OBJECTDIR}/Source/PC_AT.o.d" -o ${OBJECTDIR}/Source/PC_AT.o Source/PC_AT.c    -DXPRJ_Testing=$(CND_CONF)    $(COMPARISON_BUILD)  -DTESTING  -mdfp="${DFP_DIR}"  
	
${OBJECTDIR}/Source/Timer_Tact_286.o: Source/Timer_Tact_286.c  .generated_files/flags/Testing/6e74828e98d720339b2f2346f65be7a80607bc38 .generated_files/flags/Testing/da39a3ee5e6b4b0d3255bfef95601890afd80709
	@${MKDIR} "${OBJECTDIR}/Source" 
	@${RM} ${OBJECTDIR}/Source/Timer_Tact_286.o.d 
	@${RM} ${OBJECTDIR}/Source/Timer_Tact_286.o 
	${MP_CC}  $(MP_EXTRA_CC_PRE)  -g -x c -c -mprocessor=$(MP_PROCESSOR_OPTION)  -O3 -funroll-loops -fomit-frame-pointer -fno-common -I"Source" -I"Source/Graphics" -I"Source/AT" -I"Source/286" -I"Source/PSRAM" -I"Source/EBI" -I"Source/Touch" -I"Source/fatfs" -MP -MMD -MF "${OBJECTDIR}/Source/Timer_Tact_286.o.d" -o ${OBJECTDIR}/Source/Timer_Tact_286.o Source/Timer_Tact_286.c    -DXPRJ_Testing=$(CND_CONF)    $(COMPARISON_BUILD)  -DTESTING  -mdfp="${DFP_DIR}"  
	
${OBJECTDIR}/Source/Timer.o: Source/Timer.c  .generated_files/flags/Testing/e032d2873c8ce0acbc6930821d540677449f1469 .generated_files/flags/Testing/da39a3ee5e6b4b0d3255bfef95601890afd80709
	@${MKDIR} "${OBJECTDIR}/Source" 
	@${RM} ${OBJECTDIR}/Source/Timer.o.d 
	@${RM} ${OBJECTDIR}/Source/Timer.o 
	${MP_CC}  $(MP_EXTRA_CC_PRE)  -g -x c -c -mprocessor=$(MP_PROCESSOR_OPTION)  -O3 -funroll-loops -fomit-frame-pointer -fno-common -I"Source" -I"Source/Graphics" -I"Source/AT" -I"Source/286" -I"Source/PSRAM" -I"Source/EBI" -I"Source/Touch" -I"Source/fatfs" -MP -MMD -MF "${OBJECTDIR}/Source/Timer.o.d" -o ${OBJECTDIR}/Source/Timer.o Source/Timer.c    -DXPRJ_Testing=$(CND_CONF)    $(COMPARISON_BUILD)  -DTESTING  -mdfp="${DFP_DIR}"  
	
${OBJECTDIR}/Source/Touch/TouchScreen.o: Source/Touch/TouchScreen.c  .generated_files/flags/Testing/530475593887907fcc2945fcedc8724fbccce88b .generated_files/flags/Testing/da39a3ee5e6b4b0d3255bfef95601890afd80709
	@${MKDIR} "${OBJECTDIR}/Source/Touch" 
	@${RM} ${OBJECTDIR}/Source/Touch/TouchScreen.o.d 
	@${RM} ${OBJECTDIR}/Source/Touch/TouchScreen.o 
	${MP_CC}  $(MP_EXTRA_CC_PRE)  -g -x c -c -mprocessor=$(MP_PROCESSOR_OPTION)  -O3 -funroll-loops -fomit-frame-pointer -fno-common -I"Source" -I"Source/Graphics" -I"Source/AT" -I"Source/286" -I"Source/PSRAM" -I"Source/EBI" -I"Source/Touch" -I"Source/fatfs" -MP -MMD -MF "${OBJECTDIR}/Source/Touch/TouchScreen.o.d" -o ${OBJECTDIR}/Source/Touch/TouchScreen.o Source/Touch/TouchScreen.c    -DXPRJ_Testing=$(CND_CONF)    $(COMPARISON_BUILD)  -DTESTING  -mdfp="${DFP_DIR}"  
	
${OBJECTDIR}/Source/Touch/Touch_I2C.o: Source/Touch/Touch_I2C.c  .generated_files/flags/Testing/319e47d99de5ce87e82ffb88b647b68cc47f8f68 .generated_files/flags/Testing/da39a3ee5e6b4b0d3255bfef95601890afd80709
	@${MKDIR} "${OBJECTDIR}/Source/Touch" 
	@${RM} ${OBJECTDIR}/Source/Touch/Touch_I2C.o.d 
	@${RM} ${OBJECTDIR}/Source/Touch/Touch_I2C.o 
	${MP_CC}  $(MP_EXTRA_CC_PRE)  -g -x c -c -mprocessor=$(MP_PROCESSOR_OPTION)  -O3 -funroll-loops -fomit-frame-pointer -fno-common -I"Source" -I"Source/Graphics" -I"Source/AT" -I"Source/286" -I"Source/PSRAM" -I"Source/EBI" -I"Source/Touch" -I"Source/fatfs" -MP -MMD -MF "${OBJECTDIR}/Source/Touch/Touch_I2C.o.d" -o ${OBJECTDIR}/Source/Touch/Touch_I2C.o Source/Touch/Touch_I2C.c    -DXPRJ_Testing=$(CND_CONF)    $(COMPARISON_BUILD)  -DTESTING  -mdfp="${DFP_DIR}"  
	
endif

# ------------------------------------------------------------------------------------
# Rules for buildStep: compileCPP
ifeq ($(TYPE_IMAGE), DEBUG_RUN)
else
endif

# ------------------------------------------------------------------------------------
# Rules for buildStep: link
ifeq ($(TYPE_IMAGE), DEBUG_RUN)
${DISTDIR}/PC_AT.X.${IMAGE_TYPE}.${OUTPUT_SUFFIX}: ${OBJECTFILES}  nbproject/Makefile-${CND_CONF}.mk    
	@${MKDIR} ${DISTDIR} 
	${MP_CC} $(MP_EXTRA_LD_PRE) -g   -mprocessor=$(MP_PROCESSOR_OPTION)  -o ${DISTDIR}/PC_AT.X.${IMAGE_TYPE}.${OUTPUT_SUFFIX} ${OBJECTFILES_QUOTED_IF_SPACED}          -DXPRJ_Testing=$(CND_CONF)    $(COMPARISON_BUILD)   -mreserve=data@0x0:0x37F   -Wl,--defsym=__MPLAB_BUILD=1$(MP_EXTRA_LD_POST)$(MP_LINKER_FILE_OPTION),--defsym=__MPLAB_DEBUG=1,--defsym=__DEBUG=1,-D=__DEBUG_D,--defsym=_min_heap_size=2048,--defsym=_min_stack_size=15872,--no-code-in-dinit,--no-dinit-in-serial-mem,-Map="${DISTDIR}/${PROJECTNAME}.${IMAGE_TYPE}.map",--memorysummary,${DISTDIR}/memoryfile.xml -mdfp="${DFP_DIR}"
	
else
${DISTDIR}/PC_AT.X.${IMAGE_TYPE}.${OUTPUT_SUFFIX}: ${OBJECTFILES}  nbproject/Makefile-${CND_CONF}.mk   
	@${MKDIR} ${DISTDIR} 
	${MP_CC} $(MP_EXTRA_LD_PRE)  -mprocessor=$(MP_PROCESSOR_OPTION)  -o ${DISTDIR}/PC_AT.X.${IMAGE_TYPE}.${DEBUGGABLE_SUFFIX} ${OBJECTFILES_QUOTED_IF_SPACED}          -DXPRJ_Testing=$(CND_CONF)    $(COMPARISON_BUILD)  -Wl,--defsym=__MPLAB_BUILD=1$(MP_EXTRA_LD_POST)$(MP_LINKER_FILE_OPTION),--defsym=_min_heap_size=2048,--defsym=_min_stack_size=15872,--no-code-in-dinit,--no-dinit-in-serial-mem,-Map="${DISTDIR}/${PROJECTNAME}.${IMAGE_TYPE}.map",--memorysummary,${DISTDIR}/memoryfile.xml -mdfp="${DFP_DIR}"
	${MP_CC_DIR}\\xc32-bin2hex ${DISTDIR}/PC_AT.X.${IMAGE_TYPE}.${DEBUGGABLE_SUFFIX} 
endif


# Subprojects
.build-subprojects:


# Subprojects
.clean-subprojects:

# Clean Targets
.clean-conf: ${CLEAN_SUBPROJECTS}
	${RM} -r ${OBJECTDIR}
	${RM} -r ${DISTDIR}

# Enable dependency checking
.dep.inc: .depcheck-impl

DEPFILES=$(wildcard ${POSSIBLE_DEPFILES})
ifneq (${DEPFILES},)
include ${DEPFILES}
endif
