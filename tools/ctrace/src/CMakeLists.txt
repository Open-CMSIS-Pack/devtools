# Copyright (c) 2026 Arm Limited. All rights reserved.
#
# SPDX-License-Identifier: Apache-2.0

set(CTRACE_MODEL_HEADER_FILES
  model/CoreSightFormatter.h
  model/EtmTraceConfig.h
  model/EtmTraceEvent.h
  model/DiagnosticMessages.h
  model/MessageCatalog.inc
  model/Messages.h
  model/TraceEvent.h
  model/TraceInputChannel.h
  model/TraceMessages.h
  model/TraceRoute.h
  model/TraceSelection.h
  model/TraceStreamId.h
)
set(CTRACE_CLI_HEADER_FILES
  cli/CliOptions.h
  cli/CliParser.h
)
set(CTRACE_TRACE_RUN_HEADER_FILES
  tracerun/CtraceRunMeta.h
  tracerun/TraceRunConfig.h
  tracerun/TraceRunConfigReader.h
  tracerun/TraceRunDiscovery.h
  tracerun/YmlTraceRunConfigReader.h
)
set(CTRACE_DIAGNOSTICS_HEADER_FILES
  diagnostics/DiagnosticSink.h
  diagnostics/RawDiagnosticLocation.h
  diagnostics/RawDiagnosticSink.h
  diagnostics/TraceIssueReporter.h
)
set(CTRACE_DECODE_HEADER_FILES
  decode/CortexMPostDecoder.h
  decode/CortexMStreamDecoder.h
  decode/DecodePipeline.h
  decode/EtmRecordStore.h
  decode/EtmTraceDecoder.h
  decode/EtmRecordMapper.h
  decode/EtmInstructionDecoder.h
  decode/DwtPacketDecoder.h
  decode/OpenCsdErrorController.h
  decode/OpenCsdFormattedItmSession.h
  decode/OpenCsdItmDecoder.h
  decode/OpenCsdItmSession.h
  decode/OpenCsdPacketCollector.h
  decode/OpenCsdTraceElement.h
  decode/OpenCsdTreeSession.h
  decode/SaturatingArithmetic.h
)
set(CTRACE_OUTPUT_HEADER_FILES
  output/OutputPath.h
  output/OutputRequirements.h
  output/TraceOutput.h
  output/TraceOutputConfig.h
  output/TraceOutputLifecycle.h
  output/csv/CsvField.h
  output/csv/CsvFileOutput.h
  output/csv/CsvRowMapper.h
  output/ctf/CtfBundleOutput.h
  output/ctf/CtfEncoder.h
  output/ctf/CtfExceptionLaneTracker.h
  output/ctf/CtfGraphicalTopic.h
  output/ctf/CtfMetadataModel.h
  output/ctf/CtfMetadataWriter.h
  output/ctf/CtfSchema.h
  output/ctf/CtfStreamWriter.h
  output/ctf/CtfUuid.h
  output/ctf/TraceCompassXmlWriter.h
  output/ctf/TraceCompassXmlOutput.h
)
set(CTRACE_CONTROL_HEADER_FILES
  control/DecodeConsumers.h
  control/FileDecodeJob.h
  control/TraceDirectoryJob.h
)

source_group(TREE "${CMAKE_CURRENT_SOURCE_DIR}"
  PREFIX "Header Files"
  FILES
    ${CTRACE_MODEL_HEADER_FILES}
    ${CTRACE_CLI_HEADER_FILES}
    ${CTRACE_TRACE_RUN_HEADER_FILES}
    ${CTRACE_DIAGNOSTICS_HEADER_FILES}
    ${CTRACE_DECODE_HEADER_FILES}
    ${CTRACE_OUTPUT_HEADER_FILES}
    ${CTRACE_CONTROL_HEADER_FILES}
)

add_library(ctrace-model STATIC
  model/DiagnosticMessages.cpp
  model/Messages.cpp
  model/TraceInputChannel.cpp
  model/TraceMessages.cpp
  model/TraceSelection.cpp
  ${CTRACE_MODEL_HEADER_FILES}
)
add_library(ctrace::model ALIAS ctrace-model)
target_include_directories(ctrace-model PUBLIC
  "${CMAKE_CURRENT_SOURCE_DIR}/model"
)

add_library(ctrace-cli STATIC
  cli/CliParser.cpp
  ${CTRACE_CLI_HEADER_FILES}
)
add_library(ctrace::cli ALIAS ctrace-cli)
target_include_directories(ctrace-cli
  PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/cli"
  PRIVATE "${PROJECT_BINARY_DIR}"
)
target_link_libraries(ctrace-cli
  PUBLIC ctrace::model
  PRIVATE cxxopts
)

add_library(ctrace-trace-run STATIC
  tracerun/TraceRunConfig.cpp
  tracerun/TraceRunDiscovery.cpp
  tracerun/CtraceRunMeta.cpp
  tracerun/YmlTraceRunConfigReader.cpp
  ${CTRACE_TRACE_RUN_HEADER_FILES}
)
add_library(ctrace::trace-run ALIAS ctrace-trace-run)
target_include_directories(ctrace-trace-run PUBLIC
  "${CMAKE_CURRENT_SOURCE_DIR}/tracerun"
)
target_include_directories(ctrace-trace-run SYSTEM PRIVATE
  "${CMAKE_SOURCE_DIR}/external/yaml-cpp/include"
)
target_link_libraries(ctrace-trace-run
  PUBLIC ctrace::model
  PRIVATE yaml-cpp
)

add_library(ctrace-diagnostics STATIC
  diagnostics/DiagnosticSink.cpp
  diagnostics/RawDiagnosticSink.cpp
  diagnostics/TraceIssueReporter.cpp
  ${CTRACE_DIAGNOSTICS_HEADER_FILES}
)
add_library(ctrace::diagnostics ALIAS ctrace-diagnostics)
target_include_directories(ctrace-diagnostics PUBLIC
  "${CMAKE_CURRENT_SOURCE_DIR}/diagnostics"
)
target_link_libraries(ctrace-diagnostics PUBLIC
  ctrace::model
)

add_library(ctrace-image STATIC
  image/CodeImageProvider.h
  image/CodeImageProvider.cpp
)
add_library(ctrace::image ALIAS ctrace-image)
target_link_libraries(ctrace-image PRIVATE ctrace::model)
target_include_directories(ctrace-image PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/image")

add_library(ctrace-decode STATIC
  decode/CortexMPostDecoder.cpp
  decode/CortexMStreamDecoder.cpp
  decode/DecodePipeline.cpp
  decode/EtmRecordStore.cpp
  decode/EtmTraceDecoder.cpp
  decode/EtmRecordMapper.cpp
  decode/EtmInstructionDecoder.cpp
  decode/DwtPacketDecoder.cpp
  decode/OpenCsdErrorController.cpp
  decode/OpenCsdFormattedItmSession.cpp
  decode/OpenCsdItmDecoder.cpp
  decode/OpenCsdItmSession.cpp
  decode/OpenCsdPacketCollector.cpp
  decode/OpenCsdTreeSession.cpp
  ${CTRACE_DECODE_HEADER_FILES}
)
add_library(ctrace::decode ALIAS ctrace-decode)
target_include_directories(ctrace-decode PUBLIC
  "${CMAKE_CURRENT_SOURCE_DIR}/decode"
)
# Decode headers contain OpenCSD interface types; propagate that build-time
# dependency. ctrace installs no library headers or C++ API.
target_link_libraries(ctrace-decode PUBLIC
  ctrace::model
  ctrace::opencsd
  ctrace::diagnostics
  ctrace::image
)

add_library(ctrace-output STATIC
  output/OutputPath.cpp
  output/csv/CsvFileOutput.cpp
  output/csv/CsvRowMapper.cpp
  output/ctf/CtfBundleOutput.cpp
  output/ctf/CtfEncoder.cpp
  output/ctf/CtfExceptionLaneTracker.cpp
  output/ctf/CtfMetadataModel.cpp
  output/ctf/CtfMetadataWriter.cpp
  output/ctf/CtfStreamWriter.cpp
  output/ctf/CtfUuid.cpp
  output/ctf/TraceCompassXmlWriter.cpp
  output/ctf/TraceCompassXmlOutput.cpp
  output/OutputRequirements.cpp
  output/TraceOutputLifecycle.cpp
  ${CTRACE_OUTPUT_HEADER_FILES}
)
add_library(ctrace::output ALIAS ctrace-output)
target_include_directories(ctrace-output PUBLIC
  "${CMAKE_CURRENT_SOURCE_DIR}/output"
)
target_link_libraries(ctrace-output
  PUBLIC
    ctrace::diagnostics
    ctrace::model
  PRIVATE
    ctrace::trace-run
)

add_library(ctrace-control STATIC
  control/DecodeConsumers.cpp
  control/FileDecodeJob.cpp
  control/TraceDirectoryJob.cpp
  ${CTRACE_CONTROL_HEADER_FILES}
)
add_library(ctrace::control ALIAS ctrace-control)
target_include_directories(ctrace-control PUBLIC
  "${CMAKE_CURRENT_SOURCE_DIR}/control"
)
target_include_directories(ctrace-control PRIVATE "${PROJECT_BINARY_DIR}")
# FileDecodeJob.h exposes decoder types to build-tree consumers.
target_link_libraries(ctrace-control PUBLIC
  ctrace::cli
  ctrace::decode
  ctrace::diagnostics
  ctrace::model
  ctrace::output
  ctrace::trace-run
)
