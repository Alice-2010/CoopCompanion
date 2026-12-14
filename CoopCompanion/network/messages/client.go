package messages

import (
	"errors"
)

type ClientEventDataJoin struct {
	SessionID string `json:"session_id"`
}

type ClientEventDataLeave struct {
	SessionID string `json:"session_id"`
}

func (e ClientEventDataJoin) Validate() error {
	if e.SessionID == "" {
		return errors.New("session ID is required")
	}
	return nil
}

func (e ClientEventDataLeave) Validate() error {
	if e.SessionID == "" {
		return errors.New("session ID is required")
	}
	return nil
}
