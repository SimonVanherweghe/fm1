// SPDX-License-Identifier: MPL-2.0
// A car for proto_test.c, on Tesla's own verifier (its packages are internal: proto_test.sh puts this file in a clone).
package main

import (
	"bufio"
	"crypto/rand"
	"encoding/hex"
	"fmt"
	"os"
	"os/exec"
	"strings"

	"github.com/teslamotors/vehicle-command/internal/authentication"
	"github.com/teslamotors/vehicle-command/pkg/protocol/protobuf/carserver"
	"github.com/teslamotors/vehicle-command/pkg/protocol/protobuf/keys"
	"github.com/teslamotors/vehicle-command/pkg/protocol/protobuf/signatures"
	"github.com/teslamotors/vehicle-command/pkg/protocol/protobuf/universalmessage"
	"github.com/teslamotors/vehicle-command/pkg/protocol/protobuf/vcsec"
	"google.golang.org/protobuf/proto"
)

func must(err error) {
	if err != nil {
		fmt.Fprintln(os.Stderr, "car:", err)
		os.Exit(2)
	}
}

func main() {
	cmd := exec.Command(os.Args[1])
	cmd.Stderr = os.Stderr
	in, err := cmd.StdinPipe()
	must(err)
	out, err := cmd.StdoutPipe()
	must(err)
	must(cmd.Start())
	key, err := authentication.NewECDHPrivateKey(rand.Reader)
	must(err)
	vin := []byte("5YJ30123456789ABC")
	info := universalmessage.Domain_DOMAIN_INFOTAINMENT
	var v *authentication.Verifier
	var paired []byte
	card, drives, silent := false, 0, false
	reply := func(b []byte) {
		fmt.Fprintf(in, "< %04x%s\n", len(b), hex.EncodeToString(b))
	}
	lines := bufio.NewScanner(out)
	lines.Buffer(nil, 1<<20)
	for lines.Scan() {
		l := lines.Text()
		if l == "." {
			fmt.Fprintln(in, ".")
			continue
		}
		raw, err := hex.DecodeString(strings.TrimPrefix(l, "> "))
		must(err)
		if len(raw)-2 != int(raw[0])<<8|int(raw[1]) {
			must(fmt.Errorf("length"))
		}
		raw = raw[2:]
		if raw[0] == 0x0a { // ToVCSECMessage.signedMessage: a key offered
			var m vcsec.ToVCSECMessage
			var u vcsec.UnsignedMessage
			must(proto.Unmarshal(raw, &m))
			must(proto.Unmarshal(m.GetSignedMessage().GetProtobufMessageAsBytes(), &u))
			p := u.GetWhitelistOperation().GetAddKeyToWhitelistAndAddPermissions()
			if m.GetSignedMessage().GetSignatureType() != vcsec.SignatureType_SIGNATURE_TYPE_PRESENT_KEY || p.GetKeyRole() != keys.Role_ROLE_DRIVER ||
				u.GetWhitelistOperation().GetMetadataForKey().GetKeyFormFactor() != vcsec.KeyFormFactor_KEY_FORM_FACTOR_NFC_CARD {
				must(fmt.Errorf("the key offered: %v", &u))
			}
			paired = p.GetKey().GetPublicKeyRaw()
			b, err := proto.Marshal(&vcsec.FromVCSECMessage{SubMessage: &vcsec.FromVCSECMessage_CommandStatus{
				CommandStatus: &vcsec.CommandStatus{OperationStatus: vcsec.OperationStatus_E_OPERATIONSTATUS_WAIT}}})
			must(err)
			reply(b)
			continue
		}
		var m universalmessage.RoutableMessage
		must(proto.Unmarshal(raw, &m))
		if m.GetToDestination().GetDomain() != info {
			must(fmt.Errorf("domain"))
		}
		if silent {
			continue
		}
		r := universalmessage.RoutableMessage{ToDestination: m.GetFromDestination(), RequestUuid: m.GetUuid(),
			FromDestination: &universalmessage.Destination{SubDestination: &universalmessage.Destination_Domain{Domain: info}}}
		send := func() {
			b, err := proto.Marshal(&r)
			must(err)
			reply(b)
		}
		if q := m.GetSessionInfoRequest(); q != nil {
			if paired == nil || !card {
				card = paired != nil
				b, _ := proto.Marshal(&signatures.SessionInfo{Status: signatures.Session_Info_Status_SESSION_INFO_STATUS_KEY_NOT_ON_WHITELIST})
				r.Payload = &universalmessage.RoutableMessage_SessionInfo{SessionInfo: b}
				send()
				continue
			}
			if string(paired) != string(q.GetPublicKey()) {
				must(fmt.Errorf("another key"))
			}
			if v == nil {
				v, err = authentication.NewVerifier(key, vin, info, q.GetPublicKey())
				must(err)
			}
			must(v.SetSessionInfo(m.GetUuid(), &r))
			send()
			continue
		}
		plain, err := v.Verify(&m)
		if err != nil {
			r.SignedMessageStatus = &universalmessage.MessageStatus{OperationStatus: universalmessage.OperationStatus_E_OPERATIONSTATUS_ERROR,
				SignedMessageFault: universalmessage.MessageFault_E_MESSAGEFAULT_ERROR_INCORRECT_EPOCH}
			if drives != 4 {
				fmt.Fprintln(os.Stderr, "car: refused:", err)
			}
			send()
			continue
		}
		var a carserver.Action
		must(proto.Unmarshal(plain, &a))
		va := a.GetVehicleAction()
		res := &carserver.Response{ActionStatus: &carserver.ActionStatus{}}
		switch {
		case va.GetVehicleControlFlashLightsAction() != nil:
		case va.GetVehicleControlHonkHornAction() != nil:
			res.ActionStatus.Result = carserver.OperationStatus_E_OPERATIONSTATUS_ERROR
			res.ActionStatus.ResultReason = &carserver.ResultReason{Reason: &carserver.ResultReason_PlainText{PlainText: "no"}}
		case va.GetGetVehicleData().GetGetDriveState() != nil:
			drives++
			d := &carserver.DriveState{ShiftState: &carserver.ShiftState{Type: &carserver.ShiftState_P{P: &carserver.Void{}}}}
			if drives > 1 {
				d.ShiftState = &carserver.ShiftState{Type: &carserver.ShiftState_D{D: &carserver.Void{}}}
				d.OptionalSpeed = &carserver.DriveState_Speed{Speed: 55}
				d.OptionalSpeedFloat = &carserver.DriveState_SpeedFloat{SpeedFloat: 55.3}
				d.OptionalPower = &carserver.DriveState_Power{Power: -42}
			}
			res.ResponseMsg = &carserver.Response_VehicleData{VehicleData: &carserver.VehicleData{DriveState: d}}
		default:
			must(fmt.Errorf("an action not asked for: %v", &a))
		}
		b, err := proto.Marshal(res)
		must(err)
		r.Payload = &universalmessage.RoutableMessage_ProtobufMessageAsBytes{ProtobufMessageAsBytes: b}
		r.Flags = m.Flags
		must(v.Encrypt(&r, authentication.RequestID(&m), uint32(drives+1)))
		if drives == 3 {
			r.GetProtobufMessageAsBytes()[0] ^= 1
		}
		send()
		if drives == 4 { // asleep: another epoch
			v, err = authentication.NewVerifier(key, vin, info, paired)
			must(err)
		}
		if drives == 1005 {
			silent = true
		}
	}
	must(cmd.Wait())
}
