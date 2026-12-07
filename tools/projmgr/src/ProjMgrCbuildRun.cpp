/*
 * Copyright (c) 2020-2026 Arm Limited. All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include "ProductInfo.h"
#include "ProjMgrCbuildBase.h"
#include "ProjMgrUtils.h"
#include "ProjMgrYamlEmitter.h"
#include "ProjMgrYamlParser.h"
#include "RteFsUtils.h"

using namespace std;

// cbuild-run
class ProjMgrCbuildRun : public ProjMgrCbuildBase {
public:
  ProjMgrCbuildRun(YAML::Node node, const RunDebugType& debugRun, const std::string& directory);
protected:
  std::string m_directory;
  void SetProgrammingNode(YAML::Node node, const std::vector<AlgorithmType>& algorithms);
  void SetFlashInfoNode(YAML::Node node, const std::vector<FlashInfoType>& flashInfo);
  void SetFilesNode(YAML::Node node, const std::vector<FilesType>& outputs);
  void SetResourcesNode(YAML::Node node, const SystemResourcesType& systemResources);
  void SetDebuggerNode(YAML::Node node, const DebuggerType& debugger);
  void SetDeviceSettingsNode(YAML::Node node, const std::map<std::string, std::string>& deviceSettings);
  void SetDebugVarsNode(YAML::Node node, const DebugVarsType& debugVars);
  void SetDebugSequencesConfNode(YAML::Node node, const DebugSequencesConfType& sequenceConf);
  void SetDebugSequencesNode(YAML::Node node, const std::vector<DebugSequencesType>& algorithms);
  void SetDebugSequencesBlockNode(YAML::Node node, const std::vector<DebugSequencesBlockType>& blocks);
  void SetDebugTopologyNode(YAML::Node node, const DebugTopologyType& topology);
  void SetTraceSinksNode(YAML::Node node, const std::vector<TraceSinkType>& traceSinks);
  void SetProcessorsNode(YAML::Node node, const std::vector<ProcessorType>& processors);
  void SetDebugPortsNode(YAML::Node node, const std::vector<DebugPortType>& debugPorts);
  void SetAccessPortsNode(YAML::Node node, const std::vector<AccessPortType>& accessPorts);
  void SetDatapatchNode(YAML::Node node, const std::vector<DatapatchType>& datapatch);
  void SetGdbServerNode(YAML::Node node, const std::vector<GdbServerItem>& gdbserver);
  void SetRttNode(YAML::Node node, const std::vector<RttItem>& rtt);
  void SetStdioNode(YAML::Node node, const std::map<std::string, StdioOptionsItem>& stdio);
  void SetTraceNode(YAML::Node node, const std::vector<TraceItem>& trace);
  void SetSystemViewNode(YAML::Node node, const SystemViewItem& systemView);
};

ProjMgrCbuildRun::ProjMgrCbuildRun(YAML::Node node,
  const RunDebugType& debugRun, const std::string& directory) : m_directory(directory) {
  SetNodeValue(node[YAML_GENERATED_BY], ORIGINAL_FILENAME + string(" version ") + VERSION_STRING);
  SetNodeValue(node[YAML_SOLUTION], FormatPath(debugRun.solution, directory));
  SetNodeValue(node[YAML_TARGETTYPE], debugRun.targetType);
  SetNodeValue(node[YAML_TARGET_SET], debugRun.targetSet);
  SetNodeValue(node[YAML_COMPILER], debugRun.compiler);
  SetNodeValue(node[YAML_BOARD], debugRun.board);
  SetNodeValue(node[YAML_BOARD_PACK], debugRun.boardPack);
  if (!debugRun.boardPackPath.empty()) {
    SetNodeValue(node[YAML_BOARD_PACK_PATH], FormatPath(debugRun.boardPackPath, m_directory));
  }
  SetNodeValue(node[YAML_DEVICE], debugRun.device);
  SetNodeValue(node[YAML_DEVICE_PACK], debugRun.devicePack);
  if (!debugRun.devicePackPath.empty()) {
    SetNodeValue(node[YAML_DEVICE_PACK_PATH], FormatPath(debugRun.devicePackPath, m_directory));
  }
  if (debugRun.outputs.empty()) {
    node[YAML_OUTPUT] = YAML::Node(YAML::NodeType::Sequence);
    node[YAML_OUTPUT].SetStyle(YAML::EmitterStyle::Flow);
  } else {
    SetFilesNode(node[YAML_OUTPUT], debugRun.outputs);
  }
  SetResourcesNode(node[YAML_SYSTEM_RESOURCES], debugRun.systemResources);
  SetFilesNode(node[YAML_SYSTEM_DESCRIPTIONS], debugRun.systemDescriptions);
  SetDebuggerNode(node[YAML_DEBUGGER], debugRun.debugger);
  SetDebugVarsNode(node[YAML_DEBUG_VARS], debugRun.debugVars);
  SetDebugSequencesConfNode(node[YAML_DEBUG_SEQUENCES_CONF], debugRun.debugSequencesConf);
  SetDebugSequencesNode(node[YAML_DEBUG_SEQUENCES], debugRun.debugSequences);
  SetProgrammingNode(node[YAML_PROGRAMMING], debugRun.algorithms);
  SetFlashInfoNode(node[YAML_FLASH_INFO], debugRun.flashInfo);
  SetDebugTopologyNode(node[YAML_DEBUG_TOPOLOGY], debugRun.debugTopology);
};

void ProjMgrCbuildRun::SetProgrammingNode(YAML::Node node, const std::vector<AlgorithmType>& algorithms) {
  for (const auto& item : algorithms) {
    YAML::Node algorithmNode;
    SetNodeValue(algorithmNode[YAML_ALGORITHM], FormatPath(item.algorithm, m_directory));
    SetNodeValue(algorithmNode[YAML_START], ProjMgrUtils::ULLToHex(item.start));
    SetNodeValue(algorithmNode[YAML_SIZE], ProjMgrUtils::ULLToHex(item.size));
    SetNodeValue(algorithmNode[YAML_RAM_START], ProjMgrUtils::ULLToHex(item.ram.start));
    SetNodeValue(algorithmNode[YAML_RAM_SIZE], ProjMgrUtils::ULLToHex(item.ram.size));
    SetNodeValue(algorithmNode[YAML_PNAME], item.ram.pname);
    node.push_back(algorithmNode);
  }
}

void ProjMgrCbuildRun::SetFlashInfoNode(YAML::Node node, const std::vector<FlashInfoType>& flashInfo) {
  for (const auto& item : flashInfo) {
    YAML::Node flashInfoNode;
    SetNodeValue(flashInfoNode[YAML_NAME], item.name);
    SetNodeValue(flashInfoNode[YAML_START], ProjMgrUtils::ULLToHex(item.start));
    SetNodeValue(flashInfoNode[YAML_PAGE_SIZE], ProjMgrUtils::ULLToHex(item.pageSize));
    if (!item.blocks.empty()) {
      for (const auto& block : item.blocks) {
        YAML::Node blockNode;
        blockNode[YAML_COUNT] = block.count;
        SetNodeValue(blockNode[YAML_SIZE], ProjMgrUtils::ULLToHex(block.size));
        if (block.arg.has_value()) {
          blockNode[YAML_ARG] = block.arg.value();
        }
        flashInfoNode[YAML_BLOCKS].push_back(blockNode);
      }
    }
    if (item.blankVal.has_value()) {
      SetNodeValue(flashInfoNode[YAML_BLANK_VAL], ProjMgrUtils::ULLToHex(item.blankVal.value(), 16));
    }
    if (item.fillVal.has_value()) {
      SetNodeValue(flashInfoNode[YAML_FILL_VAL], ProjMgrUtils::ULLToHex(item.fillVal.value(), 16));
    }
    if (item.ptime.has_value()) {
      flashInfoNode[YAML_PTIME] = item.ptime.value();
    }
    if (item.etime.has_value()) {
      flashInfoNode[YAML_ETIME] = item.etime.value();
    }
    SetNodeValue(flashInfoNode[YAML_PNAME], item.pname);
    node.push_back(flashInfoNode);
  }
}

void ProjMgrCbuildRun::SetFilesNode(YAML::Node node, const std::vector<FilesType>& files) {
  for (const auto& item : files) {
    YAML::Node fileNode;
    SetNodeValue(fileNode[YAML_FILE], FormatPath(item.file, m_directory));
    SetNodeValue(fileNode[YAML_INFO], item.info);
    SetNodeValue(fileNode[YAML_TYPE], item.type);
    SetNodeValue(fileNode[YAML_PROJECT], item.project);
    SetNodeValue(fileNode[YAML_LOAD], item.load);
    if (!item.offset.empty()) {
      fileNode[YAML_LOAD_OFFSET] = ProjMgrUtils::ULLToHex(RteUtils::StringToULL(item.offset));
    }
    SetNodeValue(fileNode[YAML_PNAME], item.pname);
    node.push_back(fileNode);
  }
}

void ProjMgrCbuildRun::SetResourcesNode(YAML::Node node, const SystemResourcesType& systemResources) {
  for (const auto& item : systemResources.memories) {
    YAML::Node memoryNode;
    SetNodeValue(memoryNode[YAML_NAME], item.name);
    SetNodeValue(memoryNode[YAML_ACCESS], item.access);
    SetNodeValue(memoryNode[YAML_START], ProjMgrUtils::ULLToHex(item.start));
    SetNodeValue(memoryNode[YAML_SIZE], ProjMgrUtils::ULLToHex(item.size));
    SetNodeValue(memoryNode[YAML_PNAME], item.pname);
    SetNodeValue(memoryNode[YAML_ALIAS], item.alias);
    if (item.bDefault.has_value()) {
      memoryNode[YAML_DEFAULT] = item.bDefault.value();
    }
    SetNodeValue(memoryNode[YAML_FROM_PACK], item.fromPack);
    node[YAML_MEMORY].push_back(memoryNode);
  }
  for (const auto& item : systemResources.processors) {
    YAML::Node processorNode;
    const vector<pair<const string, const string&>> attrMap = {
      { YAML_CORE      , item.core      },
      { YAML_REVISION  , item.revision  },
      { YAML_PNAME     , item.pname     },
      { YAML_ENDIAN    , item.endian    },
      { YAML_FPU       , item.fpu       },
      { YAML_MPU       , item.mpu       },
      { YAML_DSP       , item.dsp       },
      { YAML_TRUSTZONE , item.trustzone },
      { YAML_MVE       , item.mve       },
      { YAML_PACBTI    , item.pacbti    },
    };
    for (const auto& [key, attr] : attrMap) {
      SetNodeValue(processorNode[key], attr);
    }    
    processorNode[YAML_MAX_CLOCK] = item.maxClock;
    if (item.punits.has_value()) {
      processorNode[YAML_PUNITS] = item.punits.value();
    }
    if (item.cdecp.has_value()) {
      processorNode[YAML_CDECP] = ProjMgrUtils::ULLToHex(item.cdecp.value(), 2);
    }
    node[YAML_PROCESSORS].push_back(processorNode);
  }
}

void ProjMgrCbuildRun::SetDebuggerNode(YAML::Node node, const DebuggerType& debugger) {
  if (!debugger.name.empty()) {
    SetNodeValue(node[YAML_NAME], debugger.name);
    SetNodeValue(node[YAML_INFO], debugger.info);
    SetNodeValue(node[YAML_PROTOCOL], debugger.protocol);
    if (debugger.clock.has_value()) {
      node[YAML_CLOCK] = debugger.clock.value();
    }
    if (!debugger.dbgconf.empty()) {
      SetNodeValue(node[YAML_DBGCONF], FormatPath(debugger.dbgconf, m_directory));
    }
    SetNodeValue(node[YAML_START_PNAME], debugger.startPname);
    SetGdbServerNode(node[YAML_GDBSERVER], debugger.gdbserver);
    SetStdioNode(node[YAML_STDIO], debugger.stdio);
    SetRttNode(node[YAML_RTT], debugger.rtt);
    SetTraceNode(node[YAML_TRACE], debugger.trace);
    SetSystemViewNode(node[YAML_SYSTEMVIEW], debugger.systemView);
    SetDeviceSettingsNode(node[YAML_DEVICE_SETTINGS], debugger.deviceSettings);
    SetCustomNodes(node, debugger.custom);
  }
}

void ProjMgrCbuildRun::SetDeviceSettingsNode(YAML::Node node, const map<string, string>& deviceSettings) {
  for (const auto& [key, value] : deviceSettings) {
    node[key] = value;
  }
}

void ProjMgrCbuildRun::SetGdbServerNode(YAML::Node node, const std::vector<GdbServerItem>& gdbserver) {
  for (const auto& item : gdbserver) {
    YAML::Node gdbserverNode;
    gdbserverNode[YAML_PORT] = item.port;
    SetNodeValue(gdbserverNode[YAML_PNAME], item.pname);
    node.push_back(gdbserverNode);
  }
}

void ProjMgrCbuildRun::SetStdioNode(YAML::Node node, const std::map<std::string, StdioOptionsItem>& stdio) {
  for (const auto& [pname, item] : stdio) {
    YAML::Node stdioNode;
    SetNodeValue(stdioNode[YAML_MODE], item.mode);
    SetNodeValue(stdioNode[YAML_PNAME], pname);
    stdioNode[YAML_PORT] = item.ullPort;
    if (!item.file.empty()) {
      SetNodeValue(stdioNode[YAML_FILE], FormatPath(item.file, m_directory));
    }
    if (!item.fileIn.empty()) {
      SetNodeValue(stdioNode[YAML_FILE_IN], FormatPath(item.fileIn, m_directory));
    }
    if (!item.fileOut.empty()) {
      SetNodeValue(stdioNode[YAML_FILE_OUT], FormatPath(item.fileOut, m_directory));
    }
    node.push_back(stdioNode);
  }
}

void ProjMgrCbuildRun::SetRttNode(YAML::Node node, const std::vector<RttItem>& rtt) {
  for (const auto& item : rtt) {
    YAML::Node rttNode(YAML::NodeType::Map);
    SetCustomNodes(rttNode, item.custom);
    rttNode[YAML_CHANNEL] = YAML::Node(YAML::NodeType::Sequence);
    for (const auto& channel : item.channels) {
      YAML::Node channelNode(YAML::NodeType::Map);
      SetCustomNodes(channelNode, channel.custom);
      if (!channel.fileIn.empty()) {
        SetNodeValue(channelNode[YAML_FILE_IN], FormatPath(channel.fileIn, m_directory));
      }
      if (!channel.fileOut.empty()) {
        SetNodeValue(channelNode[YAML_FILE_OUT], FormatPath(channel.fileOut, m_directory));
      }
      rttNode[YAML_CHANNEL].push_back(channelNode);
    }
    node.push_back(rttNode);
  }
}

void ProjMgrCbuildRun::SetTraceNode(YAML::Node node, const std::vector<TraceItem>& trace) {
  for (const auto& item : trace) {
    YAML::Node traceNode(YAML::NodeType::Map);
    SetCustomNodes(traceNode, item.custom);
    if (!item.file.empty()) {
      SetNodeValue(traceNode[YAML_FILE], FormatPath(item.file, m_directory));
    }
    node.push_back(traceNode);
  }
}

void ProjMgrCbuildRun::SetSystemViewNode(YAML::Node node, const SystemViewItem& systemView) {
  if (!systemView.file.empty()) {
    SetNodeValue(node[YAML_FILE], FormatPath(systemView.file, m_directory));
  }
  if (systemView.autoStart.has_value()) {
    node[YAML_AUTO_START] = systemView.autoStart.value();
  }
  if (systemView.autoStop.has_value()) {
    node[YAML_AUTO_STOP] = systemView.autoStop.value();
  }
}

void ProjMgrCbuildRun::SetDebugVarsNode(YAML::Node node, const DebugVarsType& debugVars) {
  if (!debugVars.vars.empty()) {
    SetNodeValue(node[YAML_VARS], "|\n" + debugVars.vars);
  }
}

void ProjMgrCbuildRun::SetDebugSequencesConfNode(YAML::Node node, const DebugSequencesConfType& sequenceConf) {
  SetNodeValue(node[YAML_TRACE_SETUP], sequenceConf.traceSetup);
}

void ProjMgrCbuildRun::SetDebugSequencesNode(YAML::Node node, const std::vector<DebugSequencesType>& sequences) {
  for (const auto& sequence : sequences) {
    YAML::Node sequenceNode;
    SetNodeValue(sequenceNode[YAML_NAME], sequence.name);
    SetNodeValue(sequenceNode[YAML_INFO], sequence.info);
    SetDebugSequencesBlockNode(sequenceNode[YAML_BLOCKS], sequence.blocks);
    SetNodeValue(sequenceNode[YAML_PNAME], sequence.pname);
    node.push_back(sequenceNode);
  }
}

void ProjMgrCbuildRun::SetDebugSequencesBlockNode(YAML::Node node, const std::vector<DebugSequencesBlockType>& blocks) {
  for (const auto& block : blocks) {
    if (block.execute.empty() && block.blocks.empty() && block.control_if.empty() && block.control_while.empty()) {
      continue;
    }
    YAML::Node blockNode;
    SetNodeValue(blockNode[YAML_INFO], block.info);
    SetNodeValue(blockNode[YAML_IF], block.control_if);
    SetNodeValue(blockNode[YAML_WHILE], block.control_while);
    if (block.timeout.has_value()) {
      blockNode[YAML_TIMEOUT] = block.timeout.value();
    }
    if (block.bAtomic) {
      blockNode[YAML_ATOMIC] = YAML::Null;
    }
    if (!block.execute.empty()) {
      SetNodeValue(blockNode[YAML_EXECUTE], "|\n" + block.execute);
    }
    SetDebugSequencesBlockNode(blockNode[YAML_BLOCKS], block.blocks);
    node.push_back(blockNode);
  }
}

void ProjMgrCbuildRun::SetDebugTopologyNode(YAML::Node node, const DebugTopologyType& topology) {
  SetDebugPortsNode(node[YAML_DEBUGPORTS], topology.debugPorts);
  SetProcessorsNode(node[YAML_PROCESSORS], topology.processors);
  SetTraceSinksNode(node[YAML_TRACE_SINKS], topology.traceSinks);
  if (topology.swj.has_value()) {
    node[YAML_SWJ] = topology.swj.value();
  }
  if (topology.dormant.has_value()) {
    node[YAML_DORMANT] = topology.dormant.value();
  }
  if (!topology.sdf.empty()) {
    SetNodeValue(node[YAML_SDF], FormatPath(topology.sdf, m_directory));
  }
}

void ProjMgrCbuildRun::SetTraceSinksNode(YAML::Node node, const vector<TraceSinkType>& traceSinks) {
  for (const auto& sink : traceSinks) {
    YAML::Node sinkNode;
    sinkNode[sink.type] = sink.name.empty() ? YAML::Node(YAML::Null) : YAML::Node(sink.name);
    node.push_back(sinkNode);
  }
}

void ProjMgrCbuildRun::SetDebugPortsNode(YAML::Node node, const vector<DebugPortType>& debugPorts) {
  for (const auto& dp : debugPorts) {
    YAML::Node dpNode;
    dpNode[YAML_DPID] = dp.dpid;
    if (dp.jtagTapIndex.has_value()) {
      dpNode[YAML_JTAG][YAML_TAPINDEX] = dp.jtagTapIndex.value();
    }
    if (dp.swdTargetSel.has_value()) {
      dpNode[YAML_SWD][YAML_TARGETSEL] = dp.swdTargetSel.value();
    }
    SetAccessPortsNode(dpNode[YAML_ACCESSPORTS], dp.accessPorts);
    node.push_back(dpNode);
  }
}

void ProjMgrCbuildRun::SetAccessPortsNode(YAML::Node node, const vector<AccessPortType>& accessPorts) {
  for (const auto& ap : accessPorts) {
    YAML::Node apNode;
    apNode[YAML_APID] = ap.apid;
    if (ap.index.has_value()) {
      apNode[YAML_INDEX] = ap.index.value();
    }
    if (ap.address.has_value()) {
      SetNodeValue(apNode[YAML_ADDRESS], ProjMgrUtils::ULLToHex(ap.address.value()));
    }
    if (ap.hprot.has_value()) {
      SetNodeValue(apNode[YAML_HPROT], ProjMgrUtils::ULLToHex(ap.hprot.value(), 1));
    }
    if (ap.sprot.has_value()) {
      SetNodeValue(apNode[YAML_SPROT], ProjMgrUtils::ULLToHex(ap.sprot.value(), 1));
    }
    SetDatapatchNode(apNode[YAML_DATAPATCH], ap.datapatch);
    SetAccessPortsNode(apNode[YAML_ACCESSPORTS], ap.accessPorts);
    node.push_back(apNode);
  }
}

void ProjMgrCbuildRun::SetDatapatchNode(YAML::Node node, const vector<DatapatchType>& datapatch) {
  for (const auto& patch : datapatch) {
    YAML::Node patchNode;
    SetNodeValue(patchNode[YAML_ADDRESS], ProjMgrUtils::ULLToHex(patch.address));
    SetNodeValue(patchNode[YAML_VALUE], ProjMgrUtils::ULLToHex(patch.value));
    if (patch.mask.has_value()) {
      SetNodeValue(patchNode[YAML_MASK], ProjMgrUtils::ULLToHex(patch.mask.value()));
    }
    SetNodeValue(patchNode[YAML_TYPE], patch.type);
    SetNodeValue(patchNode[YAML_INFO], patch.info);
    node.push_back(patchNode);
  }
}

void ProjMgrCbuildRun::SetProcessorsNode(YAML::Node node, const vector<ProcessorType>& processors) {
  for (const auto& processor : processors) {
    if (processor.pname.empty() && processor.resetSequence.empty() && !processor.apid.has_value()) {
      continue;
    }
    YAML::Node processorNode;
    SetNodeValue(processorNode[YAML_PNAME], processor.pname);
    if (processor.apid.has_value()) {
      processorNode[YAML_APID] = processor.apid.value();
    }
    SetNodeValue(processorNode[YAML_RESET_SEQUENCE], processor.resetSequence);
    node.push_back(processorNode);
  }
}

//-- ProjMgrYamlEmitter::GenerateCbuildRun --------------------------------------------------------
bool ProjMgrYamlEmitter::GenerateCbuildRun(const RunDebugType& debugRun) {
  // remove cbuild-run file if it was generated in the $SolutionDir()$ by csolution lower than 2.11.0
  const string olderCbuildRun = RteFsUtils::ParentPath(debugRun.solution) + '/' +
    debugRun.solutionName + '+' + debugRun.targetType + ".cbuild-run.yml";
  if (RteFsUtils::Exists(olderCbuildRun)) {
    try {
      const YAML::Node& cbuildRun = YAML::LoadFile(olderCbuildRun);
      const auto& generatedBy = cbuildRun["cbuild-run"]["generated-by"].as<string>();
      const auto& tool = RteUtils::ExtractPrefix(generatedBy, " version");
      const auto& version = RteUtils::ExtractSuffix(generatedBy, "version ");
      if (tool == "csolution" && VersionCmp::Compare(version, "2.11.0") < 0) {
        RteFsUtils::RemoveFile(olderCbuildRun);
      }
    } catch (YAML::Exception&) {}
  }

  // generate cbuild-run.yml
  m_cbuildRun = debugRun.cbuildRun;
  RteFsUtils::NormalizePath(m_cbuildRun, m_outputDir);
  const auto& cbuildRunDir = RteFsUtils::ParentPath(m_cbuildRun);

  YAML::Node rootNode;
  ProjMgrCbuildRun cbuildRun(rootNode[YAML_CBUILD_RUN], debugRun, cbuildRunDir);
  return WriteFile(rootNode, m_cbuildRun);
}
