package messages

import (
	"alice-coop-companion/config"
	"bytes"
	"encoding/json"
	"errors"
	"fmt"
	"reflect"
	"slices"
)

type PlayerType int
type GameVersionHash string
type EventType string
type data interface {
	Validate() error
}
type SocketData struct {
	Type    EventType       `json:"type"`
	Version GameVersionHash `json:"version"`
	Data    data            `json:"data,omitempty"`
}

const (
	PlayerTypeHost PlayerType = iota
	PlayerTypePartner

	// Event types for client-server communication
	ClientEventTypeHost           EventType = "host"
	ClientEventTypeJoin           EventType = "join"
	ClientEventTypeLeave          EventType = "leave"
	ClientEventTypeHeartbeat      EventType = "heartbeat"
	ClientEventTypeInputStateSend EventType = "input_state_send"

	ServerEventTypeHostAccepted      EventType = "host_accepted"
	ServerEventTypeJoinAccepted      EventType = "join_accepted"
	ServerEventTypeJoinDeclined      EventType = "join_declined"
	ServerEventTypePlayerJoined      EventType = "player_joined"
	ServerEventTypePlayerLeft        EventType = "player_left"
	ServerEventTypeForceDisconnect   EventType = "force_disconnect"
	ServerEventTypeInputStateReceive EventType = "input_state_receive"

	// SHA256 hash of the game version, used to ensure that players are running the same version of the game
	gameVersionHashSteam     GameVersionHash = "73B5DC089D2A9678A2BD519647986F23E5C705ADDDA4981029774CA179625B68"
	gameVersionHashPolishRom GameVersionHash = "2578F6BCEC330CC3B4C055FCFEEA52258FB6D3D216787B1C547C4BB56CD628F6"
)

var (
	eventTypes = []EventType{
		ClientEventTypeHost,
		ClientEventTypeJoin,
		ClientEventTypeLeave,
		ClientEventTypeHeartbeat,
		ClientEventTypeInputStateSend,
		ServerEventTypeHostAccepted,
		ServerEventTypeJoinAccepted,
		ServerEventTypeJoinDeclined,
		ServerEventTypePlayerJoined,
		ServerEventTypePlayerLeft,
		ServerEventTypeForceDisconnect,
		ServerEventTypeInputStateReceive,
	}
	eventTypeToDataType = map[EventType]reflect.Type{
		ClientEventTypeJoin:              reflect.TypeFor[ClientEventDataJoin](),
		ClientEventTypeLeave:             reflect.TypeFor[ClientEventDataLeave](),
		ClientEventTypeInputStateSend:    reflect.TypeFor[ClientEventDataInputStateSend](),
		ServerEventTypeHostAccepted:      reflect.TypeFor[ServerEventDataHostAccepted](),
		ServerEventTypeJoinAccepted:      reflect.TypeFor[ServerEventDataJoinAccepted](),
		ServerEventTypeJoinDeclined:      reflect.TypeFor[ServerEventDataJoinDeclined](),
		ServerEventTypeForceDisconnect:   reflect.TypeFor[ServerEventDataForceDisconnect](),
		ServerEventTypeInputStateReceive: reflect.TypeFor[ClientEventDataInputStateSend](),
	}
	gameVersionHashes = []GameVersionHash{
		gameVersionHashSteam,
		gameVersionHashPolishRom,
	}
)

func (s *SocketData) UnmarshalJSON(packet []byte) error {
	logger := config.GetLogger()
	var envelope struct {
		Type    EventType       `json:"type"`
		Version GameVersionHash `json:"version"`
		Data    json.RawMessage `json:"data"`
	}
	if err := json.Unmarshal(packet, &envelope); err != nil {
		return err
	}

	s.Type = envelope.Type
	s.Version = envelope.Version
	s.Data = nil

	dataType, eventHasData := eventTypeToDataType[s.Type]
	if !eventHasData {
		logger.Debug(fmt.Sprintf("Event type %q does not accept data", s.Type))
		return nil
	}

	rawData := bytes.TrimSpace(envelope.Data)
	if len(rawData) == 0 {
		return errors.New("data is required for this event type")
	}

	payload := reflect.New(dataType)
	if err := json.Unmarshal(rawData, payload.Interface()); err != nil {
		return err
	}

	typedData, ok := payload.Elem().Interface().(data)
	if !ok {
		return fmt.Errorf("payload type %s does not implement message data", dataType)
	}
	s.Data = typedData
	return nil
}

// func (g GameVersionHash) String() string {
// 	switch g {
// 	case gameVersionHashSteam:
// 		return "Steam"
// 	case gameVersionHashPolishRom:
// 		return "Polish DVDROM"
// 	default:
// 		return "Unknown"
// 	}
// }

func isClientEventType(eventType EventType) bool {
	switch eventType {
	case ClientEventTypeHost, ClientEventTypeJoin, ClientEventTypeLeave, ClientEventTypeHeartbeat, ClientEventTypeInputStateSend:
		return true
	default:
		return false
	}
}

func (s *SocketData) Validate() error {
	if !slices.Contains(eventTypes, s.Type) {
		return errors.New("invalid event type")
	}
	// Validate the game version for client events
	// Server does not need to send game hash back to the client
	if isClientEventType(s.Type) && !slices.Contains(gameVersionHashes, s.Version) {
		return errors.New("invalid game version")
	}
	// TODO: Validate client DLL versions here too - for compatibility between clients and server
	dataType, eventHasData := eventTypeToDataType[s.Type]
	if s.Data == nil && eventHasData {
		return errors.New("data is required for this event type")
	}
	if s.Data != nil {
		if !eventHasData || reflect.TypeOf(s.Data) != dataType {
			return errors.New("data type mismatch")
		}
		if err := s.Data.Validate(); err != nil {
			return err
		}
	}
	return nil
}
