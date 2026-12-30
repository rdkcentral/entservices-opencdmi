/*
 * If not stated otherwise in this file or this component's LICENSE file the
 * following copyright and licenses apply:
 *
 * Copyright 2026 RDK Management
 *
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 * http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
 */

#include <gtest/gtest.h>

#include <cstdint>
#include <string>

#include "open_cdm_impl.h"
#include "open_cdm.h"
#include "open_cdm_ext.h"
#include "FakeServerInterfaces.h"

namespace {

// FakeOpenCDMAccessor connects to a socket that does not exist, so the real
// OpenCDMAccessor methods run with no remote and must fail gracefully.
class AccessorCoverage : public ::testing::Test {
protected:
    void SetUp() override { InstallFakeAccessor(&accessor); }
    void TearDown() override { UninstallFakeAccessor(); }

    FakeOpenCDMAccessor accessor;
    OpenCDMAccessor& base() { return accessor; }
    const std::string keySystem{"com.example.drm"};
};

TEST_F(AccessorCoverage, ExtMovieSessionApisReturnFailureWithoutRemote)
{
    OpenCDMSystem* system = opencdm_create_system("com.example.drm");
    ASSERT_NE(nullptr, system);
    uint8_t buffer[16] = {};
    uint8_t licenseSize[4] = {};

    EXPECT_NE(ERROR_NONE, opencdm_create_moviesession(system, 1, buffer, sizeof(buffer), buffer, sizeof(buffer), buffer, sizeof(buffer)));
    EXPECT_NE(ERROR_NONE, opencdm_destroy_moviesession(system, 1, 7));
    EXPECT_NE(ERROR_NONE, opencdm_generate_challenge_with_version_list(system, 1, 7, buffer, sizeof(buffer), buffer, sizeof(buffer),
        buffer, sizeof(buffer), 9, buffer, sizeof(buffer), licenseSize, sizeof(licenseSize), buffer, sizeof(buffer)));
    EXPECT_NE(ERROR_NONE, opencdm_destroy_server_exchange(system, 1, buffer, sizeof(buffer)));
    EXPECT_NE(ERROR_NONE, opencdm_init_library(system));
    EXPECT_NE(ERROR_NONE, opencdm_process_license(system, 1, buffer, sizeof(buffer), buffer, sizeof(buffer), buffer, sizeof(buffer)));
    EXPECT_NE(ERROR_NONE, opencdm_destroy_cryptor(system, 1, 9));
    EXPECT_NE(ERROR_NONE, opencdm_get_library_version(system, buffer, sizeof(buffer)));
    delete system;
}

TEST_F(AccessorCoverage, ExtMovieSessionApisRejectNullSystem)
{
    uint8_t buffer[4] = {};
    EXPECT_EQ(ERROR_INVALID_ARG, opencdm_create_moviesession(nullptr, 1, buffer, 4, buffer, 4, buffer, 4));
    EXPECT_EQ(ERROR_INVALID_ARG, opencdm_destroy_moviesession(nullptr, 1, 7));
    EXPECT_EQ(ERROR_INVALID_ARG, opencdm_destroy_server_exchange(nullptr, 1, buffer, 4));
    EXPECT_EQ(ERROR_INVALID_ARG, opencdm_init_library(nullptr));
    EXPECT_EQ(ERROR_INVALID_ARG, opencdm_process_license(nullptr, 1, buffer, 4, buffer, 4, buffer, 4));
    EXPECT_EQ(ERROR_INVALID_ARG, opencdm_destroy_cryptor(nullptr, 1, 9));
    EXPECT_EQ(ERROR_INVALID_ARG, opencdm_get_library_version(nullptr, buffer, 4));
}

TEST_F(AccessorCoverage, BaseMethodsWithoutRemoteReturnDefaults)
{
    OpenCDMAccessor& a = base();
    std::string metadata;
    uint32_t length = 4;
    uint8_t buffer[16] = {};
    uint16_t rawSize = sizeof(buffer);
    uint32_t count = 0;
    RPC::IStringIterator* robustness = nullptr;
    std::string sessionId;
    Exchange::ISession* session = nullptr;

    EXPECT_EQ(Exchange::OCDM_RESULT::OCDM_S_FALSE, a.OpenCDMAccessor::Metadata(keySystem, metadata));
    EXPECT_NE(Exchange::OCDM_RESULT::OCDM_SUCCESS, a.OpenCDMAccessor::Metricdata(keySystem, length, buffer));
    EXPECT_NE(Exchange::OCDM_RESULT::OCDM_SUCCESS, a.OpenCDMAccessor::GetSupportedRobustness(keySystem, robustness));
    EXPECT_EQ(nullptr, robustness);
    EXPECT_NE(Exchange::OCDM_RESULT::OCDM_SUCCESS, a.OpenCDMAccessor::CreateSession(keySystem, 0, "cenc", buffer, sizeof(buffer),
        nullptr, 0, nullptr, sessionId, session));
    EXPECT_EQ(nullptr, session);
    EXPECT_NE(Exchange::OCDM_RESULT::OCDM_SUCCESS, a.OpenCDMAccessor::SetServerCertificate(keySystem, buffer, sizeof(buffer)));
    EXPECT_EQ(0u, a.OpenCDMAccessor::GetDrmSystemTime(keySystem));
    EXPECT_TRUE(a.OpenCDMAccessor::GetVersionExt(keySystem).empty());
    EXPECT_EQ(0u, a.OpenCDMAccessor::GetLdlSessionLimit(keySystem));
    EXPECT_FALSE(a.OpenCDMAccessor::IsSecureStopEnabled(keySystem));
    EXPECT_NE(Exchange::OCDM_RESULT::OCDM_SUCCESS, a.OpenCDMAccessor::EnableSecureStop(keySystem, true));
    EXPECT_EQ(0u, a.OpenCDMAccessor::ResetSecureStops(keySystem));
    EXPECT_NE(Exchange::OCDM_RESULT::OCDM_SUCCESS, a.OpenCDMAccessor::GetSecureStopIds(keySystem, buffer, sizeof(buffer), count));
    EXPECT_NE(Exchange::OCDM_RESULT::OCDM_SUCCESS, a.OpenCDMAccessor::GetSecureStop(keySystem, buffer, sizeof(buffer), buffer, rawSize));
    EXPECT_NE(Exchange::OCDM_RESULT::OCDM_SUCCESS, a.OpenCDMAccessor::CommitSecureStop(keySystem, buffer, sizeof(buffer), buffer, sizeof(buffer)));
    EXPECT_NE(Exchange::OCDM_RESULT::OCDM_SUCCESS, a.OpenCDMAccessor::DeleteKeyStore(keySystem));
    EXPECT_NE(Exchange::OCDM_RESULT::OCDM_SUCCESS, a.OpenCDMAccessor::DeleteSecureStore(keySystem));
    EXPECT_NE(Exchange::OCDM_RESULT::OCDM_SUCCESS, a.OpenCDMAccessor::GetKeyStoreHash(keySystem, buffer, sizeof(buffer)));
    EXPECT_NE(Exchange::OCDM_RESULT::OCDM_SUCCESS, a.OpenCDMAccessor::GetSecureStoreHash(keySystem, buffer, sizeof(buffer)));
}

TEST_F(AccessorCoverage, BaseReferenceCountingAndQueryInterface)
{
    OpenCDMAccessor& a = base();
    EXPECT_EQ(Core::ERROR_NONE, a.OpenCDMAccessor::AddRef());
    EXPECT_EQ(Core::ERROR_NONE, a.OpenCDMAccessor::Release());
    EXPECT_EQ(static_cast<void*>(static_cast<Exchange::IAccessorOCDM*>(&a)), a.OpenCDMAccessor::QueryInterface(Exchange::IAccessorOCDM::ID));
    EXPECT_EQ(nullptr, a.OpenCDMAccessor::QueryInterface(0xFFFFFFFF));
}

} // namespace
