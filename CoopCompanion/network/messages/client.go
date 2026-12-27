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

// A mimic class of XINPUT_STATE.
//
// Used here only for validating it matches the C++ class (validation).
type ClientEventDataInputStateSend struct {
	DwPacketNumber uint32 `json:"dwPacketNumber"`
	Gamepad        struct {
		WButtons      uint16 `json:"wButtons"`
		BLeftTrigger  uint8  `json:"bLeftTrigger"`
		BRightTrigger uint8  `json:"bRightTrigger"`
		SThumbLX      int16  `json:"sThumbLX"`
		SThumbLY      int16  `json:"sThumbLY"`
		SThumbRX      int16  `json:"sThumbRX"`
		SThumbRY      int16  `json:"sThumbRY"`
	} `json:"gamepad"`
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

func (e ClientEventDataInputStateSend) Validate() error {
	return nil
}
