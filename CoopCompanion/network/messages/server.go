package messages

import (
	"errors"
)

type ServerEventDataHostAccepted struct {
	SessionID string `json:"session_id"`
}

type ServerEventDataJoinAccepted struct {
	SessionID string `json:"session_id"`
}
type ServerEventDataJoinDeclined struct {
	Reason    string `json:"reason"`
	SessionID string `json:"session_id"`
}

//	type ServerEventDataPlayerJoined struct {
//		// TODO: Add configurable player name
//	}

// type ServerEventDataPlayerLeft struct {
// 	// TODO: Add configurable player name
// }

type ServerEventDataForceDisconnect struct {
	Reason string `json:"reason"`
}

func (e ServerEventDataHostAccepted) Validate() error {
	if e.SessionID == "" {
		return errors.New("session_id is required")
	}
	return nil
}

func (e ServerEventDataJoinAccepted) Validate() error {
	if e.SessionID == "" {
		return errors.New("session_id is required")
	}
	return nil
}

func (e ServerEventDataJoinDeclined) Validate() error {
	if e.Reason == "" {
		return errors.New("reason is required")
	}
	if e.SessionID == "" {
		return errors.New("session_id is required")
	}
	return nil
}

// func (ServerEventDataPlayerJoined) Validate() error { return nil }

// func (ServerEventDataPlayerLeft) Validate() error { return nil }

func (e ServerEventDataForceDisconnect) Validate() error {
	if e.Reason == "" {
		return errors.New("reason is required")
	}
	return nil
}
