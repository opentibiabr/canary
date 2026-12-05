/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#pragma once

#include <chrono>
#include <source_location>
#include <string>
#include <system_error>

#include "declarations.hpp"
// TODO: Remove circular includes (maybe shared_ptr?)
#include "server/network/message/networkmessage.hpp"

#ifndef USE_PRECOMPILED_HEADERS
	#include <list>
	#include <mutex>
#endif

static constexpr int32_t CONNECTION_WRITE_TIMEOUT = 30;
static constexpr int32_t CONNECTION_READ_TIMEOUT = 30;
// Upper bound for delivering output queued before a graceful close; afterwards the socket is force-closed.
static constexpr int32_t CONNECTION_CLOSE_LINGER_TIMEOUT = 5;
// Every queued OutputMessage owns a fixed NETWORKMESSAGE_MAXSIZE buffer (~64 KiB), so this bounds a connection's
// pending output to ~4 MiB. Small payloads are coalesced behind the in-flight entry before the limit applies.
static constexpr size_t CONNECTION_MAX_QUEUED_MESSAGES = 64;
static_assert(CONNECTION_MAX_QUEUED_MESSAGES >= 2, "Coalescing needs the in-flight entry plus one open entry");

class Protocol;
using Protocol_ptr = std::shared_ptr<Protocol>;
class ProtocolGame;
using ProtocolGame_ptr = std::shared_ptr<ProtocolGame>;
class OutputMessage;
using OutputMessage_ptr = std::shared_ptr<OutputMessage>;
class Connection;
using Connection_ptr = std::shared_ptr<Connection>;
using ConnectionWeak_ptr = std::weak_ptr<Connection>;
class ServiceBase;
using Service_ptr = std::shared_ptr<ServiceBase>;
class ServicePort;
using ServicePort_ptr = std::shared_ptr<ServicePort>;
using ConstServicePort_ptr = std::shared_ptr<const ServicePort>;
class NetworkMessage;
class TransportCodec;

enum class InitialTransportState : uint8_t {
	Pending,
	ResolvedModernDefault,
	ResolvedFromPrelude,
	ResolvedFromHint,
	Rejected,
};

class ConnectionManager {
public:
	ConnectionManager() = default;

	static ConnectionManager &getInstance();

	Connection_ptr createConnection(asio::io_service &io_service, const ConstServicePort_ptr &servicePort);
	void releaseConnection(const Connection_ptr &connection);
	void closeAll();

private:
	phmap::parallel_flat_hash_set_m<Connection_ptr> connections;
};

class Connection : public std::enable_shared_from_this<Connection> {
public:
	// Constructor
	Connection(asio::io_service &initIoService, ConstServicePort_ptr initservicePort);
	// Constructor end

	// Destructor
	~Connection() = default;

	// Singleton - ensures we don't accidentally copy it
	Connection(const Connection &) = delete;
	Connection &operator=(const Connection &) = delete;

	void close(bool force = false, const std::source_location &source = std::source_location::current());
	// Used by protocols that require server to send first
	void accept(Protocol_ptr protocolPtr);
	void acceptInternal(bool toggleParseHeader = true);

	void resumeWork();

	void send(const OutputMessage_ptr &outputMessage);

	uint32_t getIP();
	[[nodiscard]] uint16_t getLocalPort() const {
		std::scoped_lock lock(connectionLock);
		std::error_code error;
		const auto endpoint = socket.local_endpoint(error);
		return error ? 0 : endpoint.port();
	}

	void setTransportCodec(const TransportCodec &codec, InitialTransportState state = InitialTransportState::ResolvedModernDefault);
	void setInitialTransportState(InitialTransportState state);
	[[nodiscard]] const TransportCodec &getTransportCodec() const;
	[[nodiscard]] InitialTransportState getInitialTransportState() const;

private:
	void parseProxyIdentification(const std::error_code &error);
	void parseHeader(const std::error_code &error);
	void parsePacket(const std::error_code &error);

	void onWriteOperation(const std::error_code &error, size_t bytesTransferred, size_t requestedBytes, bool socketOpenAtStart);
	void logWriteError(const std::error_code &error, size_t bytesTransferred, size_t requestedBytes, bool socketOpenAtStart);

	static void handleTimeout(ConnectionWeak_ptr connectionWeak, const std::error_code &error);

	void dispatchProtocolRelease();
	void closeSocket();
	void armCloseLingerTimer();
	void logSendQueueOverflow();
	void internalWorker();
	void internalSend(const OutputMessage_ptr &outputMessage);

	asio::ip::tcp::socket &getSocket() {
		return socket;
	}

	asio::high_resolution_timer readTimer;
	asio::high_resolution_timer writeTimer;
	asio::high_resolution_timer protocolReleaseRetryTimer;
	asio::high_resolution_timer closeLingerTimer;
	std::chrono::milliseconds closeLingerTimeout = std::chrono::seconds(CONNECTION_CLOSE_LINGER_TIMEOUT);

	// Guards the socket, timers and queue: asio objects are not safe for concurrent use from the io and dispatcher threads.
	mutable std::recursive_mutex connectionLock;

	std::list<OutputMessage_ptr> messageQueue;

	ConstServicePort_ptr service_port;
	Protocol_ptr protocol;
	const TransportCodec* transportCodec = nullptr;
	InitialTransportState initialTransportState = InitialTransportState::Pending;

	asio::ip::tcp::socket socket;

	NetworkMessage m_msg;

	std::time_t timeConnected = std::chrono::system_clock::to_time_t(std::chrono::system_clock::now());
	uint32_t packetsSent = 0;
	uint32_t ip = 1;

	std::underlying_type_t<ConnectionState_t> connectionState = CONNECTION_STATE_OPEN;
	uint64_t protocolReleaseRetryAttempts = 0;
	bool receivedFirst = false;

	// Keep diagnostic identity after close() clears the gameplay IP and closes the socket.
	const uint64_t connectionId;
	std::chrono::steady_clock::time_point acceptedAt {};
	std::string remoteAddress = "unknown";
	uint16_t remotePort = 0;
	uint16_t localPort = 0;
	std::source_location closeSource;
	bool forcedClose = false;
	std::error_code firstReadError;

	friend class ServicePort;
	friend class ConnectionManager;
	friend class ConnectionWriteDiagnosticsTest;
};
