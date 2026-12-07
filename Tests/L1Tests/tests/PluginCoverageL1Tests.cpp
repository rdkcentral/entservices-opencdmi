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

#include <atomic>
#include <cstdint>
#include <cstdlib>
#include <memory>
#include <string>
#include <vector>

#include "CENCParser.h"
#include "OCDM.h"
#include "OpenCDMLogger.h"
#include "FakeServerInterfaces.h"
#include "COMLinkMock.h"
#include "FactoriesImplementation.h"
#include "ServiceMock.h"

namespace WPEFramework {
namespace OCDM {
    Exchange::IMemory* MemoryObserver(const RPC::IRemoteConnection* connection);
}
}

using namespace WPEFramework;
using WPEFramework::Plugin::CommonEncryptionData;

namespace {

// Read by the logger the first time it initialises; WARNING is the default level.
const int kLoggingEnv = setenv("RDK_ADAPTER_LOGGING_LEVEL", " level=WARNING ", 1);

// PlayReady headers are UTF-16LE; the test strings are ASCII, so every high byte is zero.
std::vector<uint8_t> Utf16(const std::string& text)
{
    std::vector<uint8_t> utf16(text.size() * 2, 0);
    for (size_t index = 0; index < text.size(); ++index) {
        utf16[index * 2] = static_cast<uint8_t>(text[index]);
    }
    return utf16;
}

void Varint(std::vector<uint8_t>& out, uint64_t value)
{
    do {
        uint8_t byte = value & 0x7F;
        value >>= 7;
        out.push_back(static_cast<uint8_t>(byte | (value ? 0x80 : 0)));
    } while (value != 0);
}

void Bytes(std::vector<uint8_t>& out, uint8_t field, const std::string& value)
{
    Varint(out, (field << 3) | 2);
    Varint(out, value.size());
    out.insert(out.end(), value.begin(), value.end());
}

std::vector<uint8_t> WidevinePssh(const std::vector<uint8_t>& payload)
{
    static const uint8_t header[] = {
        0x70, 0x73, 0x73, 0x68, 0x00, 0x00, 0x00, 0x00,
        0xed, 0xef, 0x8b, 0xa9, 0x79, 0xd6, 0x4a, 0xce,
        0xa3, 0xc8, 0x27, 0xdc, 0xd5, 0x1d, 0x21, 0xed };
    std::vector<uint8_t> box;
    const uint32_t size = 4 + sizeof(header) + 4 + payload.size();
    box.push_back(static_cast<uint8_t>(size >> 24));
    box.push_back(static_cast<uint8_t>(size >> 16));
    box.push_back(static_cast<uint8_t>(size >> 8));
    box.push_back(static_cast<uint8_t>(size));
    box.insert(box.end(), header, header + sizeof(header));
    box.push_back(0);
    box.push_back(0);
    box.push_back(static_cast<uint8_t>(payload.size() >> 8));
    box.push_back(static_cast<uint8_t>(payload.size()));
    box.insert(box.end(), payload.begin(), payload.end());
    return box;
}

TEST(PluginCoverageL1Tests, LoggerHonoursEnvironmentAndSetLogLevel)
{
    ASSERT_EQ(0, kLoggingEnv);
    const int original = OpenCDMLogging::Logging::GetLogLevel();
    EXPECT_EQ(OpenCDMLogging::Logging::WARNING, original);

    OpenCDMLogging::Logging::SetLogLevel(OpenCDMLogging::Logging::ERROR);
    EXPECT_EQ(OpenCDMLogging::Logging::ERROR, OpenCDMLogging::Logging::GetLogLevel());
    OpenCDMLogging::Logging::SetLogLevel(OpenCDMLogging::Logging::DEBUG);
    EXPECT_EQ(OpenCDMLogging::Logging::DEBUG, OpenCDMLogging::Logging::GetLogLevel());
    OpenCDMLogging::Logging::SetLogLevel(OpenCDMLogging::Logging::INFO);
    EXPECT_EQ(OpenCDMLogging::Logging::INFO, OpenCDMLogging::Logging::GetLogLevel());
    OpenCDMLogging::Logging::SetLogLevel(99);
    EXPECT_EQ(OpenCDMLogging::Logging::INFO, OpenCDMLogging::Logging::GetLogLevel());

    OpenCDMLogging::Logging::SetLogLevel(original);
    EXPECT_EQ(original, OpenCDMLogging::Logging::GetLogLevel());
}

TEST(PluginCoverageL1Tests, WidevinePsshWithAllFieldsAddsEachKeyId)
{
    const std::string kid1(16, '\x11');
    const std::string kid2(16, '\x22');
    std::vector<uint8_t> pb;
    Varint(pb, (1 << 3) | 0); Varint(pb, 1);       // algorithm AES_CTR
    Bytes(pb, 2, kid1);
    Bytes(pb, 2, kid2);
    Bytes(pb, 3, "widevine_test");
    Bytes(pb, 4, "content");
    Bytes(pb, 5, "SD");
    Bytes(pb, 6, "policy");
    Varint(pb, (7 << 3) | 0); Varint(pb, 300);
    Bytes(pb, 8, "grouped");
    Varint(pb, (9 << 3) | 0); Varint(pb, 0x63656e63);
    Varint(pb, (10 << 3) | 0); Varint(pb, 10);
    // Unknown fields of every supported wire type must be skipped.
    Varint(pb, (20 << 3) | 0); Varint(pb, 5);
    Varint(pb, (21 << 3) | 1); pb.insert(pb.end(), 8, 0xAB);
    Varint(pb, (22 << 3) | 5); pb.insert(pb.end(), 4, 0xCD);
    Bytes(pb, 23, "skip");

    const std::vector<uint8_t> box = WidevinePssh(pb);
    CommonEncryptionData parser(box.data(), static_cast<uint16_t>(box.size()));

    EXPECT_FALSE(parser.IsEmpty());
    uint8_t count = 0;
    auto keys = parser.Keys();
    while (keys.Next() == true) {
        ++count;
    }
    EXPECT_EQ(2, count);
}

TEST(PluginCoverageL1Tests, WidevinePsshWithGroupWireTypeIsRejected)
{
    std::vector<uint8_t> pb;
    Bytes(pb, 2, std::string(16, '\x33'));
    Varint(pb, (20 << 3) | 3);
    const std::vector<uint8_t> box = WidevinePssh(pb);
    CommonEncryptionData parser(box.data(), static_cast<uint16_t>(box.size()));
    EXPECT_TRUE(parser.IsEmpty());
}

TEST(PluginCoverageL1Tests, ProtobufFixedAndNestedMessages)
{
    class Inner : public Protobuf::Message {
    public:
        Inner() { Add(1, &Value, true); }
        Protobuf::Fixed32 Value;
    };
    class Outer : public Protobuf::Message {
    public:
        Outer()
        {
            Add(1, &Small);
            Add(2, &Large);
            Add(3, &Nested);
        }
        Protobuf::Fixed32 Small;
        Protobuf::Fixed64Type<uint64_t> Large;
        Inner Nested;
    };

    std::vector<uint8_t> pb;
    Varint(pb, (1 << 3) | 5); pb.insert(pb.end(), {0x01, 0x00, 0x00, 0x00});
    Varint(pb, (2 << 3) | 1); pb.insert(pb.end(), {0x02, 0, 0, 0, 0, 0, 0, 0});
    Varint(pb, (3 << 3) | 2); Varint(pb, 5);
    Varint(pb, (1 << 3) | 5); pb.insert(pb.end(), {0x07, 0x00, 0x00, 0x00});

    Outer message;
    EXPECT_EQ(Protobuf::IElement::WireType::LENGTH_DELIMITED, message.Type());
    ASSERT_TRUE(message.FromBuffer(pb.data(), static_cast<uint32_t>(pb.size())));
    EXPECT_TRUE(message.IsSet());
    EXPECT_TRUE(message.IsValid());
    EXPECT_EQ(1u, message.Small.Value());
    EXPECT_EQ(2u, message.Large.Value());
    EXPECT_EQ(7u, message.Nested.Value.Value());

    Inner missing;
    EXPECT_FALSE(missing.IsValid());
    const uint8_t shortFixed[] = {(1 << 3) | 5, 0x01};
    EXPECT_FALSE(missing.FromBuffer(shortFixed, sizeof(shortFixed)));
}

TEST(PluginCoverageL1Tests, PlayReadyXmlV4KidIsParsed)
{
    const std::vector<uint8_t> xml =
        Utf16("<WRMHEADER version=\"4.0.0.0\"><DATA><KID>q5HgCTj40kGeNVhTH9Gexw==</KID></DATA></WRMHEADER>");
    CommonEncryptionData parser(xml.data(), static_cast<uint16_t>(xml.size()));
    EXPECT_FALSE(parser.IsEmpty());
}

TEST(PluginCoverageL1Tests, PlayReadyXmlV41KidValueIsParsed)
{
    const std::vector<uint8_t> xml = Utf16(
        "<WRMHEADER version=\"4.1.0.0\"><DATA><PROTECTINFO>"
        "<KID ALGID=\"AESCTR\" VALUE=\"0IbHou/5s0yzM80yOkKEpQ==\"></KID>"
        "</PROTECTINFO></DATA></WRMHEADER>");
    CommonEncryptionData parser(xml.data(), static_cast<uint16_t>(xml.size()));
    EXPECT_FALSE(parser.IsEmpty());
}

TEST(PluginCoverageL1Tests, JsonInitDataWithKidAddsKey)
{
    const std::string json = "{\"kids\":[\"AAECAwQFBgcICQoLDA0ODw\"]}";
    CommonEncryptionData parser(reinterpret_cast<const uint8_t*>(json.data()),
                                static_cast<uint16_t>(json.size()));
    EXPECT_FALSE(parser.IsEmpty());
}

class TestOCDM : public Plugin::OCDM {
public:
    uint32_t AddRef() const override { return ++_refCount; }
    uint32_t Release() const override
    {
        const uint32_t value = --_refCount;
        return (value == 0 ? Core::ERROR_DESTRUCTION_SUCCEEDED : Core::ERROR_NONE);
    }
    mutable std::atomic<uint32_t> _refCount{1};
};

TEST(PluginCoverageL1Tests, OcdmPluginQueryInterfaceAndInbound)
{
    TestOCDM plugin;
    void* iplugin = plugin.QueryInterface(PluginHost::IPlugin::ID);
    ASSERT_NE(nullptr, iplugin);
    EXPECT_EQ(2u, plugin._refCount.load());
    static_cast<PluginHost::IPlugin*>(iplugin)->Release();
    EXPECT_EQ(nullptr, plugin.QueryInterface(Exchange::IContentDecryption::ID));
    EXPECT_EQ(nullptr, plugin.QueryInterface(Exchange::IMemory::ID));

    Web::Request request;
    plugin.Inbound(request);
    EXPECT_EQ(1u, plugin._refCount.load());
}

TEST(PluginCoverageL1Tests, OcdmDataSystemLoadsDesignators)
{
    Plugin::FakeStringIterator* entries = new Plugin::FakeStringIterator({"a", "b"});
    Plugin::OCDM::Data::System system("com.widevine.alpha", entries);
    entries->Release();
    EXPECT_EQ("com.widevine.alpha", system.Name.Value());
    EXPECT_EQ(2u, system.Designators.Length());

    Plugin::OCDM::Data::System copy(system);
    EXPECT_EQ(2u, copy.Designators.Length());

    Plugin::OCDM::Data data;
    data.Systems.Add(copy);
    EXPECT_EQ(1u, data.Systems.Length());
}

TEST(PluginCoverageL1Tests, MemoryObserverReportsCurrentProcess)
{
    Exchange::IMemory* memory = OCDM::MemoryObserver(nullptr);
    ASSERT_NE(nullptr, memory);
    EXPECT_TRUE(memory->IsOperational());
    EXPECT_EQ(1u, memory->Processes());
    static_cast<void>(memory->Resident());
    static_cast<void>(memory->Allocated());
    static_cast<void>(memory->Shared());
    Exchange::IMemory* same = memory->QueryInterface<Exchange::IMemory>();
    EXPECT_EQ(memory, same);
    same->Release();
    memory->Release();
}

TEST(PluginCoverageL1Tests, ProtobufElementsDeletedThroughInterface)
{
    std::vector<std::unique_ptr<Protobuf::IElement>> elements;
    elements.emplace_back(new Protobuf::Fixed32());
    elements.emplace_back(new Protobuf::Fixed64Type<uint64_t>());
    elements.emplace_back(new Protobuf::Utf8String());
    elements.emplace_back(new Protobuf::Bytes());
    elements.emplace_back(new Protobuf::RepeatedType<Protobuf::Bytes>());
    elements.emplace_back(new Protobuf::Message());
    elements.emplace_back(new Protobuf::UInt32());
    elements.emplace_back(new Protobuf::UInt64());

    for (const auto& element : elements) {
        EXPECT_FALSE(element->IsSet());
    }
    EXPECT_EQ(Protobuf::IElement::WireType::FIXED32, elements[0]->Type());
    EXPECT_EQ(Protobuf::IElement::WireType::FIXED64, elements[1]->Type());
    EXPECT_EQ(Protobuf::IElement::WireType::LENGTH_DELIMITED, elements[2]->Type());
    EXPECT_EQ(Protobuf::IElement::WireType::LENGTH_DELIMITED, elements[3]->Type());
    EXPECT_EQ(Protobuf::IElement::WireType::LENGTH_DELIMITED, elements[4]->Type());
    EXPECT_EQ(Protobuf::IElement::WireType::VARINT, elements[6]->Type());
    EXPECT_EQ(Protobuf::IElement::WireType::VARINT, elements[7]->Type());

    const uint8_t text[] = {0x02, 'o', 'k'};
    EXPECT_EQ(3u, elements[2]->Deserialize(text, sizeof(text)));
    EXPECT_EQ("ok", static_cast<Protobuf::Utf8String*>(elements[2].get())->Value());
}

TEST(PluginCoverageL1Tests, ProtobufScalarTypesUsableAsBaseClasses)
{
    struct Small : Protobuf::Fixed32 {};
    struct Large : Protobuf::Fixed64Type<uint64_t> {};
    struct Index : Protobuf::UInt32 {};
    struct Counter : Protobuf::UInt64 {};

    const uint8_t fixed[8] = {0x05, 0, 0, 0, 0, 0, 0, 0};
    const uint8_t varint[1] = {0x06};
    Small small;
    Large large;
    Index index;
    Counter counter;
    EXPECT_EQ(4u, small.Deserialize(fixed, sizeof(fixed)));
    EXPECT_EQ(8u, large.Deserialize(fixed, sizeof(fixed)));
    EXPECT_EQ(1u, index.Deserialize(varint, sizeof(varint)));
    EXPECT_EQ(1u, counter.Deserialize(varint, sizeof(varint)));
    EXPECT_EQ(5u, small.Value());
    EXPECT_EQ(5u, large.Value());
    EXPECT_EQ(6u, index.Value());
    EXPECT_EQ(6u, counter.Value());
}

TEST(PluginCoverageL1Tests, OcdmJsonContainersDeletedThroughBase)
{
    std::unique_ptr<Core::JSON::Container> system(new Plugin::OCDM::Data::System());
    std::unique_ptr<Core::JSON::Container> data(new Plugin::OCDM::Data());
    EXPECT_NE(nullptr, system);
    EXPECT_NE(nullptr, data);
}

TEST(PluginCoverageL1Tests, PluginModuleMetadataIsAvailable)
{
    EXPECT_NE(nullptr, WPEFramework::Core::System::ModuleBuildRef());
    static_cast<void>(WPEFramework::Core::System::ModuleServiceMetadata());
}

class FakeRemoteConnection : public RPC::IRemoteConnection {
public:
    uint32_t AddRef() const override { return Core::ERROR_NONE; }
    uint32_t Release() const override { return Core::ERROR_NONE; }
    void* QueryInterface(const uint32_t) override { return nullptr; }
    uint32_t Id() const override { return 99; }
    uint32_t RemoteId() const override { return 0; }
    void* Acquire(const uint32_t, const string&, const uint32_t, const uint32_t) override { return nullptr; }
    void Terminate() override {}
    uint32_t Launch() override { return Core::ERROR_NONE; }
    void PostMortem() override {}
};

class OcdmLifecycle : public ::testing::Test {
protected:
    void SetUp() override
    {
        // Out-of-process root, so OCDM::Initialize obtains its implementation through COMLink.
        ON_CALL(service, ConfigLine()).WillByDefault(::testing::Return(std::string("{\"root\":{\"mode\":\"Local\"}}")));
        ON_CALL(service, COMLink()).WillByDefault(::testing::Return(&comLink));
        ON_CALL(service, WebPrefix()).WillByDefault(::testing::Return(std::string("/Service/OCDM")));
        ON_CALL(service, SubSystems()).WillByDefault(::testing::Return(nullptr));
        ON_CALL(comLink, Register(::testing::An<RPC::IRemoteConnection::INotification*>()))
            .WillByDefault(::testing::SaveArg<0>(&sink));
        ON_CALL(comLink, RemoteConnection(::testing::_)).WillByDefault(::testing::Return(nullptr));
        PluginHost::IFactories::Assign(&factories);
    }
    void TearDown() override { PluginHost::IFactories::Assign(nullptr); }

    ::testing::NiceMock<ServiceMock> service;
    ::testing::NiceMock<COMLinkMock> comLink;
    ::testing::NiceMock<FactoriesImplementation> factories;
    RPC::IRemoteConnection::INotification* sink = nullptr;
};

TEST_F(OcdmLifecycle, InitializeWithoutImplementationFailsAndCleansUp)
{
    TestOCDM plugin;
    EXPECT_CALL(comLink, Instantiate(::testing::_, ::testing::_, ::testing::_)).WillOnce(::testing::Return(nullptr));
    EXPECT_CALL(comLink, Unregister(::testing::An<const RPC::IRemoteConnection::INotification*>())).Times(1);

    EXPECT_EQ("OCDM could not be instantiated.", plugin.Initialize(&service));
    ASSERT_NE(nullptr, sink);
    sink->Activated(nullptr);
    void* same = sink->QueryInterface(RPC::IRemoteConnection::INotification::ID);
    EXPECT_EQ(static_cast<void*>(sink), same);
    static_cast<RPC::IRemoteConnection::INotification*>(same)->Release();

    // A connection that is not the plugin's own must not deactivate the plugin.
    FakeRemoteConnection other;
    EXPECT_CALL(service, Submit(::testing::_, ::testing::_)).Times(0);
    sink->Deactivated(&other);
}

TEST_F(OcdmLifecycle, InitializeWithoutRemoteConnectionDeinitializesImplementation)
{
    TestOCDM plugin;
    auto* implementation = new Plugin::FakeContentDecryption();
    EXPECT_CALL(comLink, Instantiate(::testing::_, ::testing::_, ::testing::_))
        .WillOnce(::testing::DoAll(::testing::SetArgReferee<2>(1u),
            ::testing::Return(static_cast<void*>(static_cast<Exchange::IContentDecryption*>(implementation)))));

    EXPECT_EQ("OCDM crashed at initialize!", plugin.Initialize(&service));
}

TEST_F(OcdmLifecycle, ProcessHandlesSessionsAndUnsupportedRequests)
{
    TestOCDM plugin;
    EXPECT_CALL(comLink, Instantiate(::testing::_, ::testing::_, ::testing::_)).WillOnce(::testing::Return(nullptr));
    plugin.Initialize(&service);

    Web::Request request;
    request.Verb = Web::Request::HTTP_GET;
    request.Path = "/Service/OCDM/Sessions";
    EXPECT_EQ(Web::STATUS_OK, plugin.Process(request)->ErrorCode);

    request.Path = "/Service/OCDM/Designators";
    EXPECT_EQ(Web::STATUS_BAD_REQUEST, plugin.Process(request)->ErrorCode);

    request.Verb = Web::Request::HTTP_POST;
    request.Path = "/Service/OCDM/Sessions";
    EXPECT_EQ(Web::STATUS_BAD_REQUEST, plugin.Process(request)->ErrorCode);
}

} // namespace
