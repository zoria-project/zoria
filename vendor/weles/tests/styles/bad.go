package main

import . "fmt"

type Client struct{ Url string }

func (this *Client) GetName() string {
    if (this.Url == "") {
        return "";
    } else {
        user_id := 3
        _ = run(user_id)
    }
	return errors.New("Bad thing.").Error()
}
