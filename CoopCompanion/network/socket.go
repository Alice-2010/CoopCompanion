package network

import (
	"alice-coop-companion/config"
	"alice-coop-companion/network/messages"
	"bytes"
	"encoding/json"
	"errors"
	"fmt"
	"math/rand/v2"
	"net"
	"os"
	"strings"
	"sync"
	"time"
)

type SocketClient struct {
	PlayerType  messages.PlayerType
	ConnectedAt time.Time
	LastSeen    time.Time
	addr        *net.UDPAddr
}
type Session struct {
	ID        string
	CreatedAt time.Time
	Version   messages.GameVersionHash
	Clients   []SocketClient
}

const (
	serverAddress string = "0.0.0.0"
)

var (
	conn         *net.UDPConn
	sessionMutex = sync.RWMutex{}
	sessions     = map[string]Session{}
)

func ClientHeartbeatCheck() {
	logger := config.GetLogger()
	sessionMutex.RLock()
	defer sessionMutex.RUnlock()
	for sID, session := range sessions {
		for i, client := range session.Clients {
			if time.Since(client.LastSeen) > 60*time.Second {
				logger.Info(fmt.Sprintf("Client %s is offline", client.addr))
				session.Clients = append(session.Clients[:i], session.Clients[i+1:]...)
				sessions[session.ID] = session
			}
		}
		if len(session.Clients) == 0 {
			logger.Info(fmt.Sprintf("Session %s has no clients, deleting session", sID))
			delete(sessions, sID)
		}
	}
}

func createSessionID() string {
	chars := []byte("ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789")
	rand.Shuffle(len(chars), func(i, j int) { chars[i], chars[j] = chars[j], chars[i] })
	var id strings.Builder
	for i := range 14 {
		if i == 4 || i == 10 {
			id.WriteString("-")
		}
		id.WriteString(string(chars[i%len(chars)]))
	}
	return id.String()
}

func GetClientSessionFunc(s func(Session) bool, c func(SocketClient) bool) (string, *Session, int, *SocketClient) {
	sessionMutex.RLock()
	defer sessionMutex.RUnlock()
	for sID, session := range sessions {
		if s(session) {
			for index, client := range session.Clients {
				if c(client) {
					return sID, &session, index, &client
				}
			}
		}
	}
	return "", nil, -1, nil
}

func GetClientFunc(s Session, f func(SocketClient) bool) (int, *SocketClient) {
	sessionMutex.RLock()
	defer sessionMutex.RUnlock()
	for index, client := range s.Clients {
		if f(client) {
			return index, &client
		}
	}
	return -1, nil
}

func SocketListen(port int) error {
	c, err := net.ListenUDP("udp", &net.UDPAddr{
		IP:   net.ParseIP(serverAddress),
		Port: port,
	})
	if err != nil {
		return err
	}
	conn = c
	return nil
}

func SocketClose() {
	if conn == nil {
		return
	}
	sessionMutex.Lock()
	defer sessionMutex.Unlock()
	var wg sync.WaitGroup
	for _, session := range sessions {
		wg.Add(1)
		go func(s Session) {
			defer wg.Done()
			for _, client := range s.Clients {
				SocketSend(
					&client,
					&messages.SocketData{
						Type: messages.ServerEventTypeForceDisconnect,
						Data: messages.ServerEventDataForceDisconnect{
							Reason: "Server is shutting down",
						},
					},
				)
			}
			delete(sessions, s.ID)
		}(session)
	}
	wg.Wait()
	conn.Close()
}

func SocketRecv() {
	logger := config.GetLogger()
	if conn == nil {
		logger.Error("Socket is not initialized")
		return
	}
	b := make([]byte, 1024)

	// Set a read timeout to avoid blocking indefinitely
	conn.SetReadDeadline(time.Now().Add(3 * time.Second))
	n, addr, err := conn.ReadFromUDP(b)
	if err != nil {
		if errors.Is(err, net.ErrClosed) {
			logger.Error("Socket is closed")
			return
		} else if errors.Is(err, os.ErrDeadlineExceeded) {
			// Timeout occurred, continue to the next iteration to check for closing signal
			return
		}
		logger.Error(fmt.Sprintf("Error receiving data: %v", err))
		return
	}

	go handleEvent(addr, b, n)
}

func handleEvent(addr *net.UDPAddr, b []byte, n int) {
	logger := config.GetLogger()
	rawData := json.RawMessage(bytes.TrimSpace(b[:n]))
	logger.Debug(fmt.Sprintf("Received %d bytes from %s: %s", n, addr, rawData))

	data := new(messages.SocketData)
	if err := data.UnmarshalJSON(b[:n]); err != nil {
		logger.Error(fmt.Sprintf("Error unmarshaling data: %v", err))
		return
	}
	if err := data.Validate(); err != nil {
		logger.Error(fmt.Sprintf("Invalid data received: %v", err))
		return
	}

	// Determine which client sent the data
	sID, _, playerIndex, _ := GetClientSessionFunc(
		func(s Session) bool { return true }, // Match any session
		func(c SocketClient) bool { return c.addr.String() == addr.String() },
	)

	// Handle new player joining a session or creating a new session
	if playerIndex == -1 {
		sessionMutex.Lock()
		switch data.Type {
		case messages.ClientEventTypeJoin:
			sessionID := data.Data.(messages.ClientEventDataJoin).SessionID
			logger.Info(fmt.Sprintf("[%s] Player joining session: %s", sessionID, addr))
			session, ok := sessions[sessionID]
			if !ok {
				logger.Error(fmt.Sprintf("[%s] Session does not exist", sessionID))
				SocketSend(
					&SocketClient{addr: addr},
					&messages.SocketData{
						Type: messages.ServerEventTypeJoinDeclined,
						Data: messages.ServerEventDataJoinDeclined{Reason: "Session does not exist", SessionID: sessionID},
					},
				)
				sessionMutex.Unlock()
				return
			}
			if len(session.Clients) >= 2 {
				logger.Error(fmt.Sprintf("[%s] Session is full", sessionID))
				SocketSend(
					&SocketClient{addr: addr},
					&messages.SocketData{
						Type: messages.ServerEventTypeJoinDeclined,
						Data: messages.ServerEventDataJoinDeclined{Reason: "Session is full", SessionID: sessionID},
					},
				)
				sessionMutex.Unlock()
				return
			}
			now := time.Now()
			client := SocketClient{addr: addr, ConnectedAt: now, LastSeen: now, PlayerType: messages.PlayerTypePartner}
			session.Clients = append(session.Clients, client)
			sessions[sessionID] = session
			SocketSend(
				&session.Clients[0],
				// TODO: Add configurable player name
				&messages.SocketData{Type: messages.ServerEventTypePlayerJoined},
			)
			SocketSend(
				&client,
				&messages.SocketData{
					Type: messages.ServerEventTypeJoinAccepted,
					Data: messages.ServerEventDataJoinAccepted{SessionID: sessionID},
				},
			)
		case messages.ClientEventTypeHost:
			sessionID := createSessionID()
			for {
				// loop until we find a unique session ID
				if _, exists := sessions[sessionID]; !exists {
					break
				}
				sessionID = createSessionID()
			}
			logger.Info(fmt.Sprintf("[%s] Creating new session for host: %s", sessionID, addr))
			now := time.Now()
			client := SocketClient{addr: addr, ConnectedAt: now, LastSeen: now, PlayerType: messages.PlayerTypeHost}
			sessions[sessionID] = Session{
				ID:        sessionID,
				CreatedAt: now,
				Version:   data.Version,
				Clients:   []SocketClient{client},
			}
			SocketSend(
				&client,
				&messages.SocketData{
					Type: messages.ServerEventTypeHostAccepted,
					Data: messages.ServerEventDataHostAccepted{SessionID: sessionID},
				},
			)
		default:
			// Only join/host events are accepted from players not in a session already
			sessionMutex.Unlock()
			logger.Debug(fmt.Sprintf("Ignoring data from unknown client %s", addr))
			return
		}
		sessionMutex.Unlock()
	}

	// Get the newly joined client session and player information
	sID, session, playerIndex, player := GetClientSessionFunc(
		func(s Session) bool { return true }, // Match any session
		func(c SocketClient) bool { return c.addr.String() == addr.String() },
	)

	sessionMutex.Lock()
	sessions[sID].Clients[playerIndex].LastSeen = time.Now()
	sessionMutex.Unlock()
	if data.Type == messages.ClientEventTypeHeartbeat {
		logger.Debug(fmt.Sprintf("[%s] Heartbeat received from %s", sID, addr))
		// We don't want to forward heartbeat messages to the other client
		return
	}

	switch data.Type {
	case messages.ClientEventTypeLeave:
		sessionMutex.Lock()
		sessionID := data.Data.(messages.ClientEventDataLeave).SessionID
		if sessionID != sID {
			logger.Error(fmt.Sprintf("[%s] Player %s sent leave event for wrong session %s", sID, addr, sessionID))
			sessionMutex.Unlock()
			return
		}
		logger.Info(fmt.Sprintf("[%s] Client %s left the game", sID, addr))
		if len(session.Clients) == 1 {
			delete(sessions, sID)
			logger.Info(fmt.Sprintf("[%s] Last player left, deleting session", sID))
		} else if player.PlayerType == messages.PlayerTypeHost {
			// leavingClient := session.Clients[playerIndex]
			session.Clients = append(session.Clients[:playerIndex], session.Clients[playerIndex+1:]...)
			session.Clients[0].PlayerType = messages.PlayerTypeHost
			sessions[sID] = *session
			logger.Info(fmt.Sprintf("[%s] Host left, partner player has become host", sID))
			SocketSend(
				&session.Clients[0],
				// TODO: Add configurable player name
				&messages.SocketData{Type: messages.ServerEventTypePlayerLeft},
			)
		} else {
			// leavingClient := session.Clients[playerIndex]
			session.Clients = append(session.Clients[:playerIndex], session.Clients[playerIndex+1:]...)
			sessions[sID] = *session
			logger.Info(fmt.Sprintf("[%s] Player %s left, host remains", sID, addr))
			SocketSend(
				&session.Clients[0],
				// TODO: Add configurable player name
				&messages.SocketData{Type: messages.ServerEventTypePlayerLeft},
			)
		}
		sessionMutex.Unlock()
		return
	case messages.ClientEventTypeInputStateSend:
		_, otherPlayer := GetClientFunc(*session, func(c SocketClient) bool {
			return c.PlayerType != player.PlayerType
		})
		if otherPlayer == nil {
			// logger.Debug(fmt.Sprintf("No other player to forward data to for session %s", session.ID))
			return
		}
		data.Type = messages.ServerEventTypeInputStateReceive
		SocketSend(otherPlayer, data)
	}
}

func SocketSend(client *SocketClient, data *messages.SocketData) {
	logger := config.GetLogger()
	if conn == nil {
		logger.Error("Socket is not initialized")
		return
	}
	if client == nil || client.addr == nil {
		logger.Error("No destination specified")
		return
	}

	if err := data.Validate(); err != nil {
		logger.Error(fmt.Sprintf("Invalid data to send: %v", err))
		return
	}

	buffer, err := json.Marshal(data)
	if err != nil {
		logger.Error(fmt.Sprintf("Error marshaling data: %v", err))
		return
	}
	conn.SetWriteDeadline(time.Now().Add(time.Second * 5))
	if _, err := conn.WriteToUDP(buffer, client.addr); err != nil {
		logger.Error(fmt.Sprintf("Error sending data: %v", err))
		return
	}
	logger.Debug(fmt.Sprintf("Sent %d bytes to %s: %v", len(buffer), client.addr, data))
}
