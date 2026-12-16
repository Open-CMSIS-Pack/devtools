/*
 * Copyright (c) 2020-2026 Arm Limited. All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include "ProjMgr.h"
#include "ProjMgrTestEnv.h"
#include "ProjMgrYamlSchemaChecker.h"

#include "CrossPlatformUtils.h"
#include "RteFsUtils.h"
#include "gtest/gtest.h"
#include "yaml-cpp/yaml.h"

#include <fstream>
#include <map>

using namespace std;

class ProjMgrSchemaCheckerUnitTests :
  public ProjMgrYamlSchemaChecker, public ::testing::Test {
protected:
  ProjMgrSchemaCheckerUnitTests() {}
  virtual ~ProjMgrSchemaCheckerUnitTests() {}
};

TEST_F(ProjMgrSchemaCheckerUnitTests, SchemaCheck_Pass) {
  const string& filename = testinput_folder + "/TestProject/test.cproject.yml";

  EXPECT_TRUE(Validate(filename));
  EXPECT_TRUE(GetErrors().empty());
}

TEST_F(ProjMgrSchemaCheckerUnitTests, SchemaCheck_WestInvalidCompilerFilter) {
  const string filename = testoutput_folder + "/west-compiler.csolution.yml";
  {
    ofstream fileStream(filename);
    fileStream << "solution:\n"
      "  target-types:\n"
      "    - type: CM0\n"
      "      west-defs:\n"
      "        - VALUE: y\n"
      "          for-compiler: 42\n";
  }
  EXPECT_FALSE(Validate(filename));
  RteFsUtils::RemoveFile(filename);
}

TEST_F(ProjMgrSchemaCheckerUnitTests, SchemaCheck_GroupBuildScope) {
  const map<string, string> roots = {
    { "cproject", "project" }, { "clayer", "layer" }, { "cgen", "generator-import" }
  };
  for (const auto& [suffix, root] : roots) {
    const string filename = testoutput_folder + "/scope." + suffix + ".yml";
    for (const string scope : { "include", "exclude", "invalid" }) {
      SCOPED_TRACE(suffix + " " + scope);
      ASSERT_TRUE(RteFsUtils::CreateTextFile(filename, root + ":\n  groups:\n    - group: Source\n"
        "      files: [{file: main.c}]\n      build-scope: " + scope + "\n"));
      EXPECT_EQ(scope != "invalid", Validate(filename));
    }
  }
}

TEST_F(ProjMgrSchemaCheckerUnitTests, SchemaCheck_LinkTimeOptimize) {
  struct TestCase {
    string suffix;
    string yaml;
    int line;
    int indent;
  };
  const TestCase testCases[] = {
    { "csolution", "solution:\n  target-types:\n    - type: CM0\n", 4, 6 },
    { "cproject", "project:\n  groups:\n    - group: Source\n      files:\n"
      "        - file: main.c\n", 6, 10 },
  };
  for (const auto& [suffix, yaml, line, indent] : testCases) {
    const string filename = testoutput_folder + "/lto." + suffix + ".yml";
    const string marker = yaml + string(indent, ' ') + "link-time-optimize:";
    for (const string value : { "true", "false" }) {
      SCOPED_TRACE(suffix + ": " + value);
      ASSERT_TRUE(RteFsUtils::CreateTextFile(filename, marker + " " + value + "\n"));
      EXPECT_FALSE(Validate(filename));
      const auto& errors = GetErrors();
      EXPECT_EQ(1U, errors.size());
      if (!errors.empty()) {
        EXPECT_EQ(line, errors.front().m_line);
        EXPECT_EQ(indent + 1, errors.front().m_col);
      }
    }
    for (const auto& validYaml : { yaml, marker + "\n" }) {
      SCOPED_TRACE(validYaml);
      ASSERT_TRUE(RteFsUtils::CreateTextFile(filename, validYaml));
      EXPECT_TRUE(Validate(filename));
      EXPECT_TRUE(GetErrors().empty());
    }
  }

  const string filename = testoutput_folder + "/lto-group.cbuild.yml";
  ASSERT_TRUE(RteFsUtils::CreateTextFile(filename,
    "build:\n"
    "  generated-by: csolution\n"
    "  groups:\n"
    "    - group: Source\n"
    "      link-time-optimize: true\n"));
  EXPECT_TRUE(ValidateFile(filename, schema_folder + "/cbuild.schema.json"));
  EXPECT_TRUE(GetErrors().empty());
}

TEST_F(ProjMgrSchemaCheckerUnitTests, SchemaCheck_Empty_Object) {
  const string& filename = testinput_folder + "/TestProject/test_empty_object.cproject.yml";

  EXPECT_TRUE(Validate(filename));
  EXPECT_TRUE(GetErrors().empty());
}

TEST_F(ProjMgrSchemaCheckerUnitTests, SchemaCheck_LayerPattern) {
  const vector<pair<string, bool>> testCases = {
    { "test.clayer.yml", true },
    { "test.clayer.yaml", true },
    { "../path.with+symbols/test.clayer.yml", true },
    { "../path.with+symbols/test.clayer.yaml", true },
    { "$variable$", true },
    { "$Layer_Path$/test.clayer.yml", true },
    { "test.yml", false },
    { "test.cproject.yml", false },
    { "test.clayer.yml.bak", false },
    { "test.layer.clayer.yml", false },
    { "../layers/test+layer.clayer.yml", false },
    { "$variable", false },
    { "variable$", false },
    { "$$", false },
    { "$one$two$", false },
    { "", true },
  };
  const string filename = testoutput_folder + "/layer-pattern.cproject.yml";
  for (const auto& [layer, expected] : testCases) {
    {
      ofstream fileStream(filename);
      fileStream << "project:\n"
        "  layers:\n"
        "    - layer: '" << layer << "'\n";
    }
    EXPECT_EQ(expected, Validate(filename)) << "layer: " << layer;
    EXPECT_EQ(expected, GetErrors().empty()) << "layer: " << layer;
  }
  RteFsUtils::RemoveFile(filename);
}

TEST_F(ProjMgrSchemaCheckerUnitTests, SchemaCheck_Fail) {
  vector<std::pair<int, int>> expectedErrPos = {
    // line, col
    {  5  ,  3 }
  };

  const string& filename = testinput_folder +
    "/TestProject/test_schema_validation_failed.cproject.yml";
  EXPECT_FALSE(Validate(filename));

  // Check errors
  auto errList = GetErrors();
  EXPECT_EQ(errList.size(), expectedErrPos.size());
  for (auto& errPos : expectedErrPos) {
    auto errItr = find_if(errList.begin(), errList.end(),
      [&](const RteError& err) {
        return err.m_line == errPos.first && err.m_col == errPos.second;
    });
    EXPECT_TRUE(errList.end() != errItr);
  }
}

TEST_F(ProjMgrSchemaCheckerUnitTests, SchemaCheck_Yaml_File_Not_Found) {
  EXPECT_FALSE(Validate("UNKNOWN.yml"));
}

TEST_F(ProjMgrSchemaCheckerUnitTests, Schema_Not_Available) {
  string schemaSrcFile  = string(PROJMGRUNITTESTS_BIN_PATH) + "/../etc/cproject.schema.json";
  string schemaDestFile = string(PROJMGRUNITTESTS_BIN_PATH) + "/../etc/cproject.schema.json.bak";
  RteFsUtils::MoveExistingFile(schemaSrcFile, schemaDestFile);

  // Test schema check
  StdStreamRedirect streamRedirect;
  const string& expected = "yaml schemas were not found, file cannot be validated";
  const string& filename = testinput_folder + "/TestProject/test.cproject.yml";
  EXPECT_TRUE(Validate(filename));
  auto outStr = streamRedirect.GetOutString();
  EXPECT_NE(0, outStr.find(expected));

  // restoring schema file
  RteFsUtils::MoveExistingFile(schemaDestFile, schemaSrcFile);
}

TEST_F(ProjMgrSchemaCheckerUnitTests, Schema_Search_Path_1) {
  // Use schemas from current directory
  string schemaSrcDir = string(PROJMGRUNITTESTS_BIN_PATH) + "/../etc/";
  string schemaDestDir = string(PROJMGRUNITTESTS_BIN_PATH) + "/";
  RteFsUtils::MoveExistingFile(schemaSrcDir + "cproject.schema.json", schemaDestDir + "cproject.schema.json");
  RteFsUtils::MoveExistingFile(schemaSrcDir + "common.schema.json", schemaDestDir + "common.schema.json");

  // Test schema check
  StdStreamRedirect streamRedirect;
  const string& filename = testinput_folder + "/TestProject/test.cproject.yml";
  EXPECT_TRUE(Validate(filename));
  EXPECT_EQ(GetErrors().size(), 0);

  // restoring schema file
  RteFsUtils::MoveExistingFile(schemaDestDir + "cproject.schema.json", schemaSrcDir + "cproject.schema.json");
  RteFsUtils::MoveExistingFile(schemaDestDir + "common.schema.json", schemaSrcDir + "common.schema.json");
}

TEST_F(ProjMgrSchemaCheckerUnitTests, Schema_Search_Path_2) {
  // Use schema from ../../etc path
  string schemaSrcDir = string(PROJMGRUNITTESTS_BIN_PATH) + "/../etc/";
  string schemaDestDir = string(PROJMGRUNITTESTS_BIN_PATH) + "/../../etc";
  RteFsUtils::MoveExistingFile(schemaSrcDir + "cproject.schema.json", schemaDestDir + "/cproject.schema.json");
  RteFsUtils::MoveExistingFile(schemaSrcDir + "common.schema.json", schemaDestDir + "/common.schema.json");

  // Test schema check
  StdStreamRedirect streamRedirect;
  const string& filename = testinput_folder + "/TestProject/test.cproject.yml";
  EXPECT_TRUE(Validate(filename));
  EXPECT_EQ(GetErrors().size(), 0);

  // restoring schema file
  RteFsUtils::MoveExistingFile(schemaDestDir + "/cproject.schema.json", schemaSrcDir + "cproject.schema.json");
  RteFsUtils::MoveExistingFile(schemaDestDir + "/common.schema.json", schemaSrcDir + "common.schema.json");
  RteFsUtils::RemoveDir(schemaDestDir);
}

TEST_F(ProjMgrSchemaCheckerUnitTests, SchemaCheck_Pack_Selection) {
  const string& filename = testinput_folder + "/TestSolution/test_pack_selection.csolution.yml";

  EXPECT_TRUE(Validate(filename));
  EXPECT_TRUE(GetErrors().empty());
}

TEST_F(ProjMgrSchemaCheckerUnitTests, CSolution_SchemaCheck_Fail) {
  const char* invalid_schema_Ex1 = "\
solution:\n\
  created-by: test1.0.0\n\
  created-for: test@1.2\n\
  target-types:\n\
    - type: Test_Target\n\
  projects:\n\
    - project: config.cproject.yml\n\
";

  const char* invalid_schema_Ex2 = "\
solution:\n\
  created-by: astro@1-0.0\n\
  created-for: test@1.2.0.4\n\
  target-types:\n\
    - type: Test_Target\n\
  projects:\n\
    - project: config.cproject.yml\n\
";

  const char* invalid_schema_Ex3 = "\
solution:\n\
  created-by: test\n\
  created-for: test@>=1\n\
  target-types:\n\
    - type: Test_Target\n\
  projects:\n\
    - project: config.cproject.yml\n\
";

  const char* valid_schema_Ex4 = "\
solution:\n\
  created-by: test@1.0.0\n\
  created-for: test@1.2.3+ed5dsd73ks\n\
  target-types:\n\
    - type: Test_Target\n\
  projects:\n\
    - project: config.cproject.yml\n\
";

  typedef std::pair<int, int> ErrInfo;

  // missing required properties
  const char* invalid_schema_Ex5 = "\
solution:\n\
  created-by: test@1.0.0\n\
  created-for: test@1.2.3+ed5dsd73ks\n\
";

  // invalid targettypes, buildtypes and project names
  // with "." character in the name
  const char* invalid_schema_Ex6 = "\
solution:\n\
  target-types:\n\
    # invalid targettype with .\n\
    - type: CM0.Plus\n\
  build-types:\n\
    # invalid buildtype with .\n\
    - type: Debug.Test\n\
  projects:\n\
    # invalid project name with .\n\
    - project: ./TestProject1/test.project.cproject.yml\n\
";

  // invalid targettypes, buildtypes and project names
  // with "+" character in the name
  const char* invalid_schema_Ex7 = "\
solution:\n\
  target-types:\n\
    # invalid targettype with +\n\
    - type: CM0+Plus\n\
  build-types:\n\
    # invalid buildtype with +\n\
    - type: Debug+Test\n\
  projects:\n\
    # invalid project name with +\n\
    - project: test+project.cproject.yml\n\
";

  // valid contexts types
  const char* valid_schema_Ex8 = "\
solution:\n\
  target-types:\n\
    - type: target\n\
  build-types:\n\
    - type: build\n\
  projects:\n\
    - project: config.cproject.yml\n\
      for-context:\n\
        - .build+target\n\
        - .build\n\
        - +target\n\
        - +target.build\n\
        - .Build_Test-0123+Target_Test-0123\n\
        - .build-_length_32_with_limited_ch+target-_len_32_with_limited_char\n\
";

  // invalid for contexts
  const char* invalid_schema_Ex9 = "\
solution:\n\
  target-types:\n\
    - type: target\n\
  build-types:\n\
    - type: build\n\
  projects:\n\
    - project: config.cproject.yml\n\
      for-context:\n\
        - .build+target-_lenth_greater_than_32_characters\n\
";

  // invalid for contexts
  const char* invalid_schema_Ex10 = "\
solution:\n\
  target-types:\n\
    - type: target\n\
  build-types:\n\
    - type: build\n\
  projects:\n\
    - project: config.cproject.yml\n\
      for-context:\n\
        - .build+target~!@#$%^&*()_+={}[]; '\\,.,/\n\
";

  // invalid for contexts
  const char* invalid_schema_Ex11 = "\
solution:\n\
  target-types:\n\
    - type: target\n\
  build-types:\n\
    - type: build\n\
  projects:\n\
    - project: config.cproject.yml\n\
      for-context:\n\
        - .build+target.build\n\
";

  // invalid for contexts
  const char* invalid_schema_Ex12 = "\
solution:\n\
  target-types:\n\
    - type: target\n\
  build-types:\n\
    - type: build\n\
  projects:\n\
    - project: config.cproject.yml\n\
      for-context:\n\
        - .build+target+target\n\
";

  // invalid for contexts
  const char* invalid_schema_Ex13 = "\
solution:\n\
  target-types:\n\
    - type: target\n\
  build-types:\n\
    - type: build\n\
  projects:\n\
    - project: config.cproject.yml\n\
      for-context:\n\
        - .build-_lenth_greater_than_32_characters+target\n\
";

  // invalid for contexts
  const char* invalid_schema_Ex14 = "\
solution:\n\
  target-types:\n\
    - type: target\n\
  build-types:\n\
    - type: build\n\
  projects:\n\
    - project: config.cproject.yml\n\
      for-context:\n\
        - .build.build+target\n\
";

  // invalid for contexts
  const char* invalid_schema_Ex15 = "\
solution:\n\
  target-types:\n\
    - type: target\n\
  build-types:\n\
    - type: build\n\
  projects:\n\
    - project: config.cproject.yml\n\
      for-context:\n\
        - project\n\
";

  // invalid for contexts
  const char* invalid_schema_Ex16 = "\
solution:\n\
  target-types:\n\
    - type: target\n\
  build-types:\n\
    - type: build\n\
  projects:\n\
    - project: config.cproject.yml\n\
      for-context:\n\
        - project.build\n\
";

  // invalid for contexts
  const char* invalid_schema_Ex17 = "\
solution:\n\
  target-types:\n\
    - type: target\n\
  build-types:\n\
    - type: build\n\
  projects:\n\
    - project: config.cproject.yml\n\
      for-context:\n\
        - project.build+target\n\
";

  // invalid for contexts
  const char* invalid_schema_Ex18 = "\
solution:\n\
  target-types:\n\
    - type: target\n\
  build-types:\n\
    - type: build\n\
  projects:\n\
    - project: config.cproject.yml\n\
      for-context:\n\
        - project+target.build\n\
";

vector<ErrInfo> expectedErrPos = {
    // line, col
    {  2  ,  3 },
    {  3  ,  3 },
  };

  vector<std::tuple<const char*, bool, vector<ErrInfo>>> vecTestData = {
    // data, expectedRetVal, errorPos
    {invalid_schema_Ex1, false, expectedErrPos},
    {invalid_schema_Ex2, false, expectedErrPos },
    {invalid_schema_Ex3, false, expectedErrPos },
    {valid_schema_Ex4,   true,  vector<ErrInfo>{} },
    {invalid_schema_Ex5, false, vector<ErrInfo>{ {1,1}} },
    {invalid_schema_Ex6, false, vector<ErrInfo>{ {4,7}, {7,7}, {10,7}} },
    {invalid_schema_Ex7, false, vector<ErrInfo>{ {4,7}, {7,7}, {10,7}} },
    {valid_schema_Ex8, true, vector<ErrInfo>{} },
    {invalid_schema_Ex9, false, vector<ErrInfo>{ {8,7}} },
    {invalid_schema_Ex10, false, vector<ErrInfo>{ {8,7}} },
    {invalid_schema_Ex11, false, vector<ErrInfo>{ {8,7}} },
    {invalid_schema_Ex12, false, vector<ErrInfo>{ {8,7}} },
    {invalid_schema_Ex13, false, vector<ErrInfo>{ {8,7}} },
    {invalid_schema_Ex14, false, vector<ErrInfo>{ {8,7}} },
    {invalid_schema_Ex15, false, vector<ErrInfo>{ {8,7}} },
    {invalid_schema_Ex16, false, vector<ErrInfo>{ {8,7}} },
    {invalid_schema_Ex17, false, vector<ErrInfo>{ {8,7}} },
    {invalid_schema_Ex18, false, vector<ErrInfo>{ {8,7}} }

  };

  auto writeFile = [](const string& filePath, const char* data) {
    ofstream fileStream(filePath);
    fileStream << data;
    fileStream << endl;
    fileStream << flush;
    fileStream.close();
  };

  const string& filename = testoutput_folder +
    "/test_schema_validation.csolution.yml";
  for (auto [data, expectRetVal, errorPos] : vecTestData) {
    writeFile(filename, data);
    EXPECT_EQ(expectRetVal, Validate(filename)) << "failed for: " << data;

    // Check errors
    auto errList = GetErrors();
    EXPECT_EQ(errList.size(), expectRetVal ? 0 : errorPos.size()) << "failed for: " << data;
    for (auto& err : errList) {
      auto errItr = find_if(errorPos.begin(), errorPos.end(),
        [&](const std::pair<int,int>& errPos) {
          return err.m_line == errPos.first && err.m_col == errPos.second;
        });
      EXPECT_TRUE(errorPos.end() != errItr) << "failed for: " << data;
    }
  }
}

TEST_F(ProjMgrSchemaCheckerUnitTests, SchemaCheck_Setup_Linker) {
  typedef std::pair<int, int> ErrInfo;

  // only for-context
  const char* valid_setup_schema_Ex1 = "\
project:\n\
  setups:\n\
    - setup: debug Setup\n\
      for-context: +Debug\n\
      define:\n\
        - TEST: 1\n\
";

  //only not-for-context
  const char* valid_setup_schema_Ex2 = "\
project:\n\
  setups:\n\
    - setup: Release Setup\n\
      not-for-context: +Release\n\
      optimize: speed\n\
";

  // neither for-context not not-for-context present
  const char* valid_setup_schema_Ex3 = "\
project:\n\
  setups:\n\
    - setup: test\n\
      misc:\n\
        - Link:\n\
          - --verbose\n\
";

  // both for-context and not-for-context
  const char* invalid_setup_schema_Ex1 = "\
project:\n\
  setups:\n\
    - setup: test\n\
      for-context: +Debug\n\
      not-for-context: +Release\n\
";

  // No setup string
  const char* invalid_setup_schema_Ex2 = "\
project:\n\
  setups:\n\
    - setup:\n\
      for-context: +Debug\n\
";

  const char* valid_linker_schema_Ex1 = "\
project:\n\
  linker:\n\
    - script: MyLinker.scf.src\n\
      for-context: +Debug\n\
";

  const char* valid_linker_schema_Ex2 = "\
project:\n\
  linker:\n\
    - script: MyLinker.scf.src\n\
      not-for-context: +Debug\n\
";

  const char* valid_linker_schema_Ex3 = "\
project:\n\
  linker:\n\
    - script: MyLinker.scf.src\n\
      for-compiler: AC6\n\
    - script: MyLinker.ld\n\
      for-compiler: CLANG\n\
";

  const char* invalid_linker_schema_Ex1 = "\
project:\n\
  linker:\n\
    - script: MyLinker.scf.src\n\
      for-context: +Debug\n\
      not-for-context: +Release\n\
";

  const char* invalid_linker_schema_Ex2 = "\
project:\n\
  linker:\n\
    - script: MyLinker.scf.src\n\
      for-context: +Debug\n\
      invalid: 1\n\
";

  vector<std::tuple<const char*, bool, vector<ErrInfo>>> vecTestData = {
    // data, expectedRetVal, errorPos
    { valid_setup_schema_Ex1, true, vector<ErrInfo>{ } },
    { valid_setup_schema_Ex2, true, vector<ErrInfo>{ } },
    { valid_setup_schema_Ex3, true, vector<ErrInfo>{ } },
    { invalid_setup_schema_Ex1, false, vector<ErrInfo>{ {3,7} } },
    { invalid_setup_schema_Ex2, false, vector<ErrInfo>{ {3,7} } },
    { valid_linker_schema_Ex1, true, vector<ErrInfo>{ } },
    { valid_linker_schema_Ex2, true, vector<ErrInfo>{ } },
    { valid_linker_schema_Ex3, true, vector<ErrInfo>{ } },
    { invalid_linker_schema_Ex1, false, vector<ErrInfo>{ {3,7} } },
    { invalid_linker_schema_Ex2, false, vector<ErrInfo>{ {5,7} } }
  };

  auto writeFile = [](const string& filePath, const char* data) {
    ofstream fileStream(filePath);
    fileStream << data;
    fileStream << endl;
    fileStream << flush;
    fileStream.close();
    };

  const string& filename = testoutput_folder +
    "/test_schema_validation.cproject.yml";
  for (auto [data, expectRetVal, errorPos] : vecTestData) {
    writeFile(filename, data);
    EXPECT_EQ(expectRetVal, Validate(filename)) << "failed for: " << data;

    // Check errors
    auto errList = GetErrors();
    EXPECT_EQ(errList.size(), expectRetVal ? 0 : errorPos.size()) << "failed for: " << data;
    for (auto& err : errList) {
      auto errItr = find_if(errorPos.begin(), errorPos.end(),
        [&](const std::pair<int, int>& errPos) {
          return err.m_line == errPos.first && err.m_col == errPos.second;
        });
      EXPECT_TRUE(errorPos.end() != errItr) << "failed for: " << data;
    }
  }
}

TEST_F(ProjMgrSchemaCheckerUnitTests, SchemaCheck_define) {
  vector<std::pair<int, int>> expectedErrPos = {
    // line, col
    {  10  ,  11 },
    {  11  ,  11 },
    {  12  ,  11 }
  };

  const string& filename = testinput_folder +
    "/TestSolution/test_validate_define_syntax.csolution.yml";
  EXPECT_FALSE(Validate(filename));

  // Check errors
  auto errList = GetErrors();
  EXPECT_EQ(errList.size(), expectedErrPos.size());
  for (auto& errPos : expectedErrPos) {
    auto errItr = find_if(errList.begin(), errList.end(),
      [&](const RteError& err) {
        return err.m_line == errPos.first && err.m_col == errPos.second;
      });
    EXPECT_TRUE(errList.end() != errItr);
  }
}

TEST_F(ProjMgrSchemaCheckerUnitTests, SchemaCheck_Output_Type) {
  vector<std::pair<int, int>> expectedErrPos = {
    // line, col
    {  4  ,  7 },
    {  6  ,  7 }
  };
  const string& filename = testinput_folder + "/TestProject/incomplete_output_type.cproject.yml";
  EXPECT_FALSE(Validate(filename));

  // Check errors
  auto errList = GetErrors();
  EXPECT_EQ(errList.size(), expectedErrPos.size());
  for (auto& errPos : expectedErrPos) {
    auto errItr = find_if(errList.begin(), errList.end(),
      [&](const RteError& err) {
        return err.m_line == errPos.first && err.m_col == errPos.second;
      });
    EXPECT_TRUE(errList.end() != errItr);
  }
}

TEST_F(ProjMgrSchemaCheckerUnitTests, SchemaCheck_ConfigFile_Base_Update) {
  const string& filename = testinput_folder + "/TestSolution/TestBaseUpdate/ref/project.Debug+CM0.cbuild.yml";

  EXPECT_TRUE(Validate(filename));
  EXPECT_TRUE(GetErrors().empty());
}

TEST_F(ProjMgrSchemaCheckerUnitTests, SchemaCheck_CbuildSet_Contexts) {
  vector<std::pair<int, int>> expectedErrPos = {
    // line, col
    {  11  ,  7 },
    {  12  ,  7 },
    {  13  ,  7 },
    {  14  ,  7 },
    {  15  ,  7 },
    {  16  ,  7 },
    {  17  ,  7 },
    {  18  ,  7 },
    {  19  ,  7 }
  };

  const string& filename = testinput_folder +
    "/TestSolution/invalid_contexts_schema.cbuild-set.yml";
  EXPECT_FALSE(Validate(filename));

  // Check errors
  auto errList = GetErrors();
  ASSERT_EQ(errList.size(), expectedErrPos.size());
  for (auto& errPos : expectedErrPos) {
    auto errItr = find_if(errList.begin(), errList.end(),
      [&](const RteError& err) {
        return err.m_line == errPos.first && err.m_col == errPos.second;
      });
    EXPECT_TRUE(errList.end() != errItr);
  }
}

TEST_F(ProjMgrSchemaCheckerUnitTests, SchemaCheck_CbuildRun) {
    vector<std::pair<int, int>> expectedErrPos = {
        // line, col
        {  109  ,  9 },
        {  110  ,  9 },
        {  122  , 13 },
        {  124  , 13 },
        {  127  , 13 },
        {  128  ,  9 },
        {  133  ,  5 }
    };

    const string& filename = testinput_folder +
        "/TestRunDebug/invalid_telnet_rtt_schema.cbuild-run.yml";
    EXPECT_FALSE(Validate(filename));

    // Check errors
    auto errList = GetErrors();
    ASSERT_EQ(errList.size(), expectedErrPos.size());
    for (auto& errPos : expectedErrPos) {
        auto errItr = find_if(errList.begin(), errList.end(),
            [&](const RteError& err) {
                return err.m_line == errPos.first && err.m_col == errPos.second;
            });
        EXPECT_TRUE(errList.end() != errItr);
    }
}

TEST_F(ProjMgrSchemaCheckerUnitTests, SchemaCheck_StdioRttFiles) {
  const auto debugger = YAML::Load(R"(
name: CMSIS-DAP
stdio:
  - mode: file
    file-in: ../stdio.in
    file-out: ../stdio.out
rtt:
  - channel:
      - number: 2
        mode: file
        file-in: ../rtt2.in
        file-out: ../rtt2.out
      - number: 3
        mode: file
)");
  for (const auto& extension : { "csolution", "cbuild-run" }) {
    YAML::Node root;
    YAML::Node debugNode;
    if (string(extension) == "csolution") {
      root = YAML::Load("solution: {target-types: [{type: SingleCore, target-set: [{set: null}]}]}");
      root["solution"]["target-types"][0]["target-set"][0]["debugger"] = YAML::Clone(debugger);
      debugNode.reset(root["solution"]["target-types"][0]["target-set"][0]["debugger"]);
    }
    else {
      root = YAML::Load("cbuild-run: {generated-by: test, output: [{file: test.elf, type: elf, load: image+symbols}]}");
      root["cbuild-run"]["debugger"] = YAML::Clone(debugger);
      debugNode.reset(root["cbuild-run"]["debugger"]);
    }
    const string filename = testoutput_folder + "/stdio-rtt." + extension + ".yml";
    const auto validate = [&]() {
      stringstream content;
      content << root;
      EXPECT_TRUE(RteFsUtils::CreateTextFile(filename, content.str()));
      return Validate(filename);
    };
    EXPECT_TRUE(validate());
    debugNode["telnet"] = YAML::Clone(debugNode["stdio"]);
    debugNode.remove("stdio");
    EXPECT_TRUE(validate());
    debugNode["telnet"][0]["mode"] = "rtt";
    EXPECT_FALSE(validate());
    debugNode["telnet"][0]["mode"] = "file";
    for (const auto& key : { "file-in", "file-out" }) {
      debugNode["telnet"][0][key] = 123;
      EXPECT_FALSE(validate());
      debugNode["telnet"][0][key] = "capture";
      debugNode["rtt"][0]["channel"][0][key] = 123;
      EXPECT_FALSE(validate());
      debugNode["rtt"][0]["channel"][0][key] = "capture";
    }
    debugNode["stdio"] = YAML::Clone(debugNode["telnet"]);
    debugNode.remove("telnet");
    debugNode["stdio"][0]["mode"] = "rtt";
    EXPECT_FALSE(validate());
    debugNode["stdio"][0]["mode"] = "file";
    debugNode["rtt"][0]["channel"][0]["mode"] = "invalid";
    EXPECT_FALSE(validate());
    EXPECT_TRUE(RteFsUtils::RemoveFile(filename));
  }
}
